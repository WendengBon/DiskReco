// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "cli/commands.h"

#include "carve/carver.h"
#include "fs/fs_detect.h"
#include "fs/fat/fat_scan.h"
#include "fs/fat/fat_volume.h"
#include "fs/mbr.h"
#include "fs/ntfs/ntfs_scan.h"
#include "fs/ntfs/ntfs_volume.h"
#include "platform/console.h"
#include "platform/disk_io.h"
#include "platform/same_disk.h"
#include "platform/utf.h"
#include "recovery/recover.h"
#include "recovery/report.h"
#include "recovery/recovery_writer.h"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace diskreco::cli {
namespace {

constexpr uint64_t kSectorSize = 512;

std::wstring format_bytes(uint64_t bytes) {
    const wchar_t* units[] = {L"B", L"KiB", L"MiB", L"GiB", L"TiB"};
    double value = static_cast<double>(bytes);
    size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < 5) {
        value /= 1024.0;
        ++unit;
    }
    wchar_t buffer[64];
    if (unit == 0) {
        std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%llu B",
                      static_cast<unsigned long long>(bytes));
    } else {
        std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%.1f %ls",
                      value, units[unit]);
    }
    return buffer;
}

std::wstring format_offset(uint64_t offset) {
    wchar_t buffer[64];
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"0x%llx",
                  static_cast<unsigned long long>(offset));
    return buffer;
}

class Source {
public:
    bool open(const Options& options, std::string& error);

    BlockReader& reader() { return *window_; }
    const MbrInfo& mbr() const { return mbr_; }
    bool mbr_ok() const { return mbr_ok_; }
    const std::string& mbr_error() const { return mbr_error_; }
    const FileSystemProbe& probe() const { return probe_; }
    const DiskInfo& disk_info() const { return disk_info_; }
    uint64_t base_offset() const { return base_; }
    uint64_t extent_size() const { return size_; }
    int partition() const { return partition_; }
    const std::wstring& partition_description() const { return partition_description_; }

    bool wants_ntfs(const Options& options) const;
    bool wants_fat(const Options& options) const;

private:
    DiskInfo disk_info_;
    std::unique_ptr<DiskReader> disk_reader_;
    std::unique_ptr<WindowReader> window_;
    MbrInfo mbr_;
    bool mbr_ok_ = false;
    std::string mbr_error_;
    FileSystemProbe probe_;
    uint64_t base_ = 0;
    uint64_t size_ = 0;
    int partition_ = 0;
    std::wstring partition_description_;
};

bool Source::wants_ntfs(const Options& options) const {
    if (options.fs == "ntfs") {
        return true;
    }
    return options.fs == "auto" && probe_.kind == FileSystemKind::Ntfs;
}

bool Source::wants_fat(const Options& options) const {
    if (options.fs == "fat") {
        return true;
    }
    return options.fs == "auto" && is_fat(probe_.kind);
}

bool Source::open(const Options& options, std::string& error) {
    Disk disk;
    if (!Disk::open_read_only(options.source, disk, error)) {
        return false;
    }
    disk_info_ = disk.info();

    disk_reader_ = std::make_unique<DiskReader>(std::move(disk));

    std::string mbr_error;
    mbr_ok_ = read_mbr(*disk_reader_, mbr_, mbr_error);
    mbr_error_ = mbr_ok_ ? std::string() : mbr_error;

    base_ = 0;
    size_ = disk_info_.size;

    if (options.whole) {
        partition_ = 0;
        size_ = disk_info_.size;
    } else if (options.have_offset) {
        if (options.offset >= disk_info_.size) {
            error = "the --offset value is beyond the end of the source";
            return false;
        }
        base_ = options.offset;
        size_ = options.have_length
                    ? std::min(options.length, disk_info_.size - base_)
                    : disk_info_.size - base_;
    } else if (options.partition != 0) {
        if (!mbr_ok_) {
            error = "the source has no readable MBR, so --partition cannot be used";
            return false;
        }
        if (static_cast<size_t>(options.partition) > mbr_.partitions.size()) {
            error = "partition index is outside the MBR partition table";
            return false;
        }
        const MbrPartition& entry =
            mbr_.partitions[static_cast<size_t>(options.partition - 1)];
        const uint64_t start = static_cast<uint64_t>(entry.start_lba) * kSectorSize;
        const uint64_t extent = static_cast<uint64_t>(entry.sector_count) * kSectorSize;
        if (start >= disk_info_.size) {
            error = "selected partition starts beyond the end of the source";
            return false;
        }
        base_ = start;
        size_ = std::min(extent, disk_info_.size - start);
        partition_ = options.partition;
        wchar_t description[160];
        std::swprintf(description,
                      sizeof(description) / sizeof(description[0]),
                      L"partition %d (type 0x%02X %hs), LBA %lu, %ls",
                      options.partition, entry.type,
                      partition_type_name(entry.type).c_str(),
                      static_cast<unsigned long>(entry.start_lba),
                      format_bytes(size_).c_str());
        partition_description_ = description;
    } else {
        // Probe the whole source first.  A superfloppy (filesystem at sector 0)
        // needs no partition selection.
        WindowReader root(*disk_reader_, 0, disk_info_.size);
        FileSystemProbe root_probe;
        std::string probe_error;
        if (!probe_filesystem(root, root_probe, probe_error)) {
            error = probe_error;
            return false;
        }
        if (root_probe.kind != FileSystemKind::Unknown) {
            size_ = disk_info_.size;
        } else if (mbr_ok_ && mbr_.partitions.size() == 1) {
            const MbrPartition& entry = mbr_.partitions.front();
            const uint64_t start = static_cast<uint64_t>(entry.start_lba) * kSectorSize;
            const uint64_t extent =
                static_cast<uint64_t>(entry.sector_count) * kSectorSize;
            base_ = start;
            size_ = std::min(extent, disk_info_.size - start);
            partition_ = 1;
            const std::string type_name = partition_type_name(entry.type);
            wchar_t description[256];
            std::swprintf(description,
                          sizeof(description) / sizeof(description[0]),
                          L"partition 1 (auto-selected; type 0x%02X %hs)",
                          entry.type, type_name.c_str());
            partition_description_ = description;
        } else if (mbr_ok_ && mbr_.partitions.size() > 1) {
            error = "the source has an MBR with " +
                    std::to_string(mbr_.partitions.size()) +
                    " partitions; select one with --partition <n>";
            return false;
        } else {
            error = "no recognized NTFS or FAT filesystem at the start of the source. "
                    "Use --partition, --offset, or --whole.";
            return false;
        }
    }

    if (size_ < 512) {
        error = "the selected extent is smaller than one sector";
        return false;
    }
    if (options.have_length) {
        size_ = std::min(size_, options.length);
        if (size_ < 512) {
            error = "the selected extent is smaller than one sector";
            return false;
        }
    }
    window_ = std::make_unique<WindowReader>(*disk_reader_, base_, size_);

    std::string probe_error;
    if (!probe_filesystem(*window_, probe_, probe_error)) {
        error = probe_error;
        return false;
    }
    if (probe_.kind == FileSystemKind::Unknown && options.fs != "auto") {
        probe_.kind = options.fs == "ntfs" ? FileSystemKind::Ntfs
                                           : FileSystemKind::Fat16;
        probe_.name = options.fs == "ntfs" ? "NTFS (forced)" : "FAT (forced)";
        probe_.detail = "filesystem detection overridden by --fs";
    }
    return true;
}

void print_mbr(const Source& source) {
    if (!source.mbr_ok()) {
        console::write_out(L"Partition table: none (" +
                           utf::widen(source.mbr_error()) + L")\n");
        return;
    }
    const MbrInfo& mbr = source.mbr();
    if (mbr.partitions.empty() && !mbr.protective_gpt) {
        console::write_out(L"Partition table: none (sector 0 looks like a "
                           L"whole-volume boot sector)\n");
        return;
    }
    console::write_out(L"Partition table: MBR, signature OK, disk signature " +
                       format_offset(mbr.disk_signature) + L"\n");
    for (size_t i = 0; i < mbr.partitions.size(); ++i) {
        const MbrPartition& entry = mbr.partitions[i];
        wchar_t line[256];
        std::swprintf(line, sizeof(line) / sizeof(line[0]),
                      L"  %2llu: type 0x%02X (%-13hs) start LBA %10lu  %10ls  %ls%s\n",
                      static_cast<unsigned long long>(i + 1), entry.type,
                      partition_type_name(entry.type).c_str(),
                      static_cast<unsigned long>(entry.start_lba),
                      format_bytes(static_cast<uint64_t>(entry.sector_count) *
                                   kSectorSize)
                          .c_str(),
                      entry.bootable ? L"bootable" : L"",
                      entry.logical ? L" logical" : L"");
        console::write_out(line);
    }
    for (const std::string& warning : mbr.warnings) {
        console::write_out(L"  warning: " + utf::widen(warning) + L"\n");
    }
}

void print_ntfs_details(BlockReader& reader, uint64_t base, const wchar_t* label) {
    ntfs::Volume volume;
    std::string error;
    if (!ntfs::Volume::open(reader, volume, error)) {
        console::write_out(std::wstring(L"Filesystem: NTFS detected at ") +
                           format_offset(base) + L", but parsing failed: " +
                           utf::widen(error) + L"\n");
        return;
    }
    const ntfs::BootSector& boot = volume.boot();
    wchar_t detail[320];
    std::swprintf(detail, sizeof(detail) / sizeof(detail[0]),
                  L"%ls\n"
                  L"  Version: NTFS %u.%u\n"
                  L"  Cluster size: %llu bytes\n"
                  L"  Sector size: %u bytes\n"
                  L"  $MFT: LCN %llu (offset 0x%llx)\n"
                  L"  File record size: %u bytes\n"
                  L"  $MFT records: %llu\n"
                  L"  Volume serial: 0x%016llx\n",
                  label, boot.major_version, boot.minor_version,
                  static_cast<unsigned long long>(boot.cluster_size()),
                  boot.bytes_per_sector,
                  static_cast<unsigned long long>(boot.mft_lcn),
                  static_cast<unsigned long long>(boot.mft_byte_offset()),
                  volume.record_size(),
                  static_cast<unsigned long long>(volume.record_count()),
                  static_cast<unsigned long long>(boot.volume_serial));
    console::write_out(detail);
    for (const std::string& warning : volume.warnings()) {
        console::write_out(L"  warning: " + utf::widen(warning) + L"\n");
    }
}

void print_fat_details(BlockReader& reader, uint64_t base, const wchar_t* label) {
    fat::Volume volume;
    std::string error;
    std::vector<std::string> warnings;
    if (!fat::Volume::open(reader, volume, error, warnings)) {
        console::write_out(std::wstring(L"Filesystem: FAT detected at ") +
                           format_offset(base) + L", but parsing failed: " +
                           utf::widen(error) + L"\n");
        return;
    }
    const fat::BootSector& boot = volume.boot();
    wchar_t detail[320];
    std::swprintf(detail, sizeof(detail) / sizeof(detail[0]),
                  L"%ls\n"
                  L"  Cluster size: %llu bytes\n"
                  L"  Sector size: %u bytes\n"
                  L"  Clusters: %llu\n"
                  L"  FATs: %u, FAT size: %llu sectors\n"
                  L"  Root entries: %u\n",
                  label, static_cast<unsigned long long>(boot.cluster_size()),
                  boot.bytes_per_sector,
                  static_cast<unsigned long long>(boot.cluster_count()),
                  boot.fat_count,
                  static_cast<unsigned long long>(boot.fat_size_sectors()),
                  boot.root_entry_count);
    console::write_out(detail);
    for (const std::string& warning : warnings) {
        console::write_out(L"  warning: " + utf::widen(warning) + L"\n");
    }
}

void print_warnings(const std::vector<std::string>& warnings) {
    for (const std::string& warning : warnings) {
        console::write_err(L"warning: " + utf::widen(warning) + L"\n");
    }
}

bool check_report_location(const Source& source, const Options& options,
                           std::string& error);

std::wstring source_label(const Source& source, const Options& options) {
    if (source.partition() != 0) {
        return options.source + L" [" + source.partition_description() + L"]";
    }
    return options.source;
}

int command_info(const Options& options) {
    Source source;
    std::string error;
    if (!source.open(options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    console::write_out(L"DiskReco " + utf::widen(DISKRECO_VERSION_STRING) + L"\n");
    console::write_out(L"Source: " + options.source + L"\n");
    console::write_out(L"Size: " + format_bytes(source.disk_info().size) + L" (" +
                       std::to_wstring(source.disk_info().size) + L" bytes)\n");
    console::write_out(L"Type: " +
                       std::wstring(source.disk_info().device ? L"raw device"
                                                              : L"image file") +
                       L", sector size " +
                       std::to_wstring(source.disk_info().sector_size) + L" bytes\n");

    print_mbr(source);

    if (source.partition() != 0) {
        console::write_out(L"Selected: " + source.partition_description() + L"\n");
        console::write_out(L"Partition offset: " + format_offset(source.base_offset()) +
                           L", size " + format_bytes(source.extent_size()) + L"\n");
    }

    const std::wstring label =
        L"Filesystem: " + utf::widen(source.probe().name) + L" at " +
        format_offset(source.base_offset());
    if (source.probe().kind == FileSystemKind::Ntfs ||
        options.fs == "ntfs") {
        print_ntfs_details(source.reader(), source.base_offset(), label.c_str());
    } else if (is_fat(source.probe().kind) || options.fs == "fat") {
        print_fat_details(source.reader(), source.base_offset(), label.c_str());
    } else {
        console::write_out(L"Filesystem: unrecognized (" +
                           utf::widen(source.probe().detail) + L")\n");
    }
    return 0;
}

struct ScanOutcome {
    std::vector<recovery::Record> records;
    uint64_t entries_found = 0;
    uint64_t directories = 0;
};

void print_ntfs_entries(const std::vector<ntfs::DeletedEntry>& entries,
                        const ntfs::ScanStats& stats, ScanOutcome& outcome) {
    for (const ntfs::DeletedEntry& entry : entries) {
        recovery::Record record;
        record.category = "ntfs";
        record.source_path = entry.path;
        record.size = entry.size;
        record.status = "listed";
        record.issue = entry.issue;
        outcome.records.push_back(std::move(record));

        wchar_t line[512];
        std::swprintf(line, sizeof(line) / sizeof(line[0]),
                      L"%ls %-7ls %10ls  record %-10llu %ls\n",
                      entry.recoverable ? L"[deleted]" : L"[skipped]",
                      entry.directory ? L"<DIR>" : L"file",
                      format_bytes(entry.size).c_str(),
                      static_cast<unsigned long long>(entry.record_index),
                      entry.path.c_str());
        console::write_out(line);
        if (!entry.issue.empty()) {
            console::write_out(L"          note: " + utf::widen(entry.issue) + L"\n");
        }
    }
    outcome.entries_found = entries.size();
    for (const ntfs::DeletedEntry& entry : entries) {
        if (entry.directory) {
            ++outcome.directories;
        }
    }
    console::write_out(L"\nDeleted records: " + std::to_wstring(stats.records_deleted) +
                       L", reported: " + std::to_wstring(entries.size()) +
                       L", empty slots: " + std::to_wstring(stats.empty_slots) +
                       L", corrupt records: " + std::to_wstring(stats.corrupt_records) +
                       L"\n");
}

void print_fat_entries(const std::vector<fat::DeletedEntry>& entries,
                       const fat::ScanStats& stats, ScanOutcome& outcome) {
    for (const fat::DeletedEntry& entry : entries) {
        recovery::Record record;
        record.category = "fat";
        record.source_path = entry.path;
        record.size = entry.size;
        record.status = "listed";
        record.issue = entry.issue;
        outcome.records.push_back(std::move(record));

        wchar_t line[512];
        std::swprintf(line, sizeof(line) / sizeof(line[0]),
                      L"%ls %-7ls %10ls  %ls\n",
                      entry.recoverable ? L"[deleted]" : L"[skipped]",
                      entry.directory ? L"<DIR>" : L"file",
                      format_bytes(entry.size).c_str(), entry.path.c_str());
        console::write_out(line);
        if (!entry.issue.empty()) {
            console::write_out(L"          note: " + utf::widen(entry.issue) + L"\n");
        }
    }
    outcome.entries_found = entries.size();
    for (const fat::DeletedEntry& entry : entries) {
        if (entry.directory) {
            ++outcome.directories;
        }
    }
    console::write_out(L"\nDeleted entries: " + std::to_wstring(stats.deleted_entries) +
                       L", reported: " + std::to_wstring(entries.size()) +
                       L", directories visited: " +
                       std::to_wstring(stats.directories_visited) + L"\n");
}

bool scan_ntfs(Source& source, const Options& options, ScanOutcome& outcome,
               std::string& error) {
    ntfs::Volume volume;
    if (!ntfs::Volume::open(source.reader(), volume, error)) {
        return false;
    }
    print_warnings(volume.warnings());

    ntfs::ScanOptions scan_options;
    scan_options.include_directories = options.include_directories;
    scan_options.max_records = options.max_records;
    const bool interactive = console::stderr_is_console();
    scan_options.progress = [interactive](uint64_t done, uint64_t total) {
        if (interactive && total != 0) {
            wchar_t line[128];
            std::swprintf(line, sizeof(line) / sizeof(line[0]),
                          L"\rScanning $MFT: %llu/%llu", 
                          static_cast<unsigned long long>(done),
                          static_cast<unsigned long long>(total));
            console::write_err(line);
        }
        return true;
    };

    std::vector<ntfs::DeletedEntry> entries;
    ntfs::ScanStats stats;
    std::vector<std::string> warnings;
    if (!ntfs::scan_deleted(volume, scan_options, entries, stats, error, warnings)) {
        return false;
    }
    if (interactive) {
        console::write_err(L"\r");
    }
    print_warnings(warnings);
    print_ntfs_entries(entries, stats, outcome);
    return true;
}

bool scan_fat(Source& source, const Options& options, ScanOutcome& outcome,
              std::string& error) {
    fat::Volume volume;
    std::vector<std::string> warnings;
    if (!fat::Volume::open(source.reader(), volume, error, warnings)) {
        return false;
    }
    print_warnings(warnings);

    fat::ScanOptions scan_options;
    scan_options.include_directories = options.include_directories;
    std::vector<fat::DeletedEntry> entries;
    fat::ScanStats stats;
    if (!fat::scan_deleted(volume, scan_options, entries, stats, error, warnings)) {
        return false;
    }
    print_warnings(warnings);
    print_fat_entries(entries, stats, outcome);
    return true;
}

int command_scan(const Options& options) {
    Source source;
    std::string error;
    if (!source.open(options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    ScanOutcome outcome;
    bool ok = false;
    if (!check_report_location(source, options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }
    if (source.wants_ntfs(options)) {
        ok = scan_ntfs(source, options, outcome, error);
    } else if (source.wants_fat(options)) {
        ok = scan_fat(source, options, outcome, error);
    } else {
        error = "no supported filesystem found; use --fs ntfs or --fs fat to override";
    }
    if (!ok) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    if (!options.report.empty()) {
        recovery::ReportMetadata metadata;
        metadata.source = source_label(source, options);
        metadata.filesystem = source.probe().name;
        metadata.mode = "scan";
        metadata.build = DISKRECO_BUILD_LABEL;
        metadata.partition = source.partition();
        recovery::ReportSummary summary;
        summary.entries_found = outcome.entries_found;
        std::string report_error;
        if (!recovery::write_json_report(options.report, metadata, outcome.records,
                                         summary, report_error)) {
            console::write_err(L"error: " + utf::widen(report_error) + L"\n");
            return 1;
        }
        console::write_out(L"Report: " + options.report + L"\n");
    }
    return 0;
}

bool check_output_location(const Source& source, const Options& options,
                           const std::wstring& output_root, std::string& error) {
    if (!source.disk_info().device) {
        return true;  // image file: any output location is safe
    }
    std::wstring detail;
    const SameDisk result =
        compare_output_disk(options.source, output_root, detail);
    if (result == SameDisk::Same) {
        error = utf::narrow(L"Refusing to write recovered data to the same physical "
                            L"drive being read. " + detail +
                            L". Choose an output directory on another disk.");
        return false;
    }
    if (result == SameDisk::Unknown) {
        console::write_err(L"warning: " + detail +
                           L"; make sure the output is not on the source drive.\n");
    } else if (result == SameDisk::Different) {
        console::write_out(L"Output location: " + detail + L"\n");
    }
    return true;
}

// Returns the deepest existing ancestor of `path`.  Used to check the target
// volume before creating a single directory on a possibly-source disk.
std::wstring nearest_existing_path(const std::wstring& path) {
    wchar_t absolute[32768];
    const DWORD length = ::GetFullPathNameW(path.c_str(),
                                             sizeof(absolute) / sizeof(absolute[0]),
                                             absolute, nullptr);
    if (length == 0 || length >= sizeof(absolute) / sizeof(absolute[0])) {
        return path;
    }
    std::wstring candidate = absolute;
    while (candidate.size() > 3) {
        const DWORD attributes = ::GetFileAttributesW(candidate.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            return candidate;
        }
        const size_t slash = candidate.find_last_of(L"\\/");
        if (slash == std::wstring::npos || slash == 0) {
            break;
        }
        candidate.resize(slash);
        if (candidate.size() == 2 && candidate[1] == L':') {
            candidate += L'\\';
        }
    }
    return candidate;
}

std::wstring canonical_path(const std::wstring& path) {
    wchar_t absolute[32768];
    const DWORD length = ::GetFullPathNameW(path.c_str(),
                                             sizeof(absolute) / sizeof(absolute[0]),
                                             absolute, nullptr);
    if (length == 0 || length >= sizeof(absolute) / sizeof(absolute[0])) {
        return path;
    }
    return absolute;
}

// Reports are written with CREATE_ALWAYS.  Make sure the report can never be
// the source image itself, and (for raw devices) never on the source disk.
bool check_report_location(const Source& source, const Options& options,
                           std::string& error) {
    if (options.report.empty()) {
        return true;
    }
    if (_wcsicmp(canonical_path(options.report).c_str(),
                 canonical_path(options.source).c_str()) == 0) {
        error = "The report path is the source path; choose a different file.";
        return false;
    }
    if (!source.disk_info().device) {
        return true;
    }
    std::wstring detail;
    const SameDisk result = compare_output_disk(
        options.source, nearest_existing_path(options.report), detail);
    if (result == SameDisk::Same) {
        error = utf::narrow(L"Refusing to write the report to the physical drive "
                            L"being read. " + detail +
                            L". Choose a path on another disk.");
        return false;
    }
    if (result == SameDisk::Unknown) {
        console::write_err(L"warning: " + detail +
                           L"; make sure the report is not on the source drive.\n");
    }
    return true;
}

int command_recover(const Options& options) {
    Source source;
    std::string error;
    if (!source.open(options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    // Check the target volume before creating any directory, so a refusal
    // cannot write even an empty directory to the source disk.
    if (!check_output_location(source, options,
                               nearest_existing_path(options.output), error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    recovery::Writer writer;
    if (!writer.open(options.output, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }
    if (!check_report_location(source, options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    ScanOutcome outcome;
    recovery::Stats stats;
    std::vector<recovery::Record> records;

    if (source.wants_ntfs(options)) {
        ntfs::Volume volume;
        std::vector<std::string> warnings;
        if (!ntfs::Volume::open(source.reader(), volume, error)) {
            console::write_err(L"error: " + utf::widen(error) + L"\n");
            return 1;
        }
        print_warnings(volume.warnings());
        ntfs::ScanOptions scan_options;
        scan_options.include_directories = options.include_directories;
        scan_options.max_records = options.max_records;
        std::vector<ntfs::DeletedEntry> entries;
        ntfs::ScanStats scan_stats;
        if (!ntfs::scan_deleted(volume, scan_options, entries, scan_stats, error,
                                warnings)) {
            console::write_err(L"error: " + utf::widen(error) + L"\n");
            return 1;
        }
        print_warnings(warnings);
        print_ntfs_entries(entries, scan_stats, outcome);
        recovery::recover_ntfs(volume, entries, writer, records, stats);
    } else if (source.wants_fat(options)) {
        fat::Volume volume;
        std::vector<std::string> warnings;
        if (!fat::Volume::open(source.reader(), volume, error, warnings)) {
            console::write_err(L"error: " + utf::widen(error) + L"\n");
            return 1;
        }
        print_warnings(warnings);
        std::vector<fat::DeletedEntry> entries;
        fat::ScanStats scan_stats;
        fat::ScanOptions scan_options;
        scan_options.include_directories = options.include_directories;
        if (!fat::scan_deleted(volume, scan_options, entries, scan_stats, error,
                               warnings)) {
            console::write_err(L"error: " + utf::widen(error) + L"\n");
            return 1;
        }
        print_warnings(warnings);
        print_fat_entries(entries, scan_stats, outcome);
        recovery::recover_fat(volume, entries, writer, records, stats,
                              options.fat32_deep);
    } else {
        error = "no supported filesystem found; use --fs ntfs or --fs fat to override";
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    console::write_out(L"\nRecovered: " + std::to_wstring(stats.files_recovered) +
                       L", partial: " + std::to_wstring(stats.files_partial) +
                       L", skipped: " + std::to_wstring(stats.files_skipped) +
                       L", directories: " +
                       std::to_wstring(stats.directories_created) + L", bytes: " +
                       format_bytes(stats.bytes_written) + L"\n");
    console::write_out(L"Output: " + writer.root() + L"\n");

    if (!options.report.empty()) {
        recovery::ReportMetadata metadata;
        metadata.source = source_label(source, options);
        metadata.filesystem = source.probe().name;
        metadata.mode = "recover";
        metadata.build = DISKRECO_BUILD_LABEL;
        metadata.partition = source.partition();
        recovery::ReportSummary summary;
        summary.entries_found = outcome.entries_found;
        summary.files_recovered = stats.files_recovered;
        summary.files_partial = stats.files_partial;
        summary.files_skipped = stats.files_skipped;
        summary.directories_created = stats.directories_created;
        summary.bytes_written = stats.bytes_written;
        std::string report_error;
        if (!recovery::write_json_report(options.report, metadata, records, summary,
                                         report_error)) {
            console::write_err(L"error: " + utf::widen(report_error) + L"\n");
            return 1;
        }
        console::write_out(L"Report: " + options.report + L"\n");
    }
    return 0;
}

int command_carve(const Options& options) {
    Source source;
    std::string error;
    if (!source.open(options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    if (!check_output_location(source, options,
                               nearest_existing_path(options.output), error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    recovery::Writer writer;
    if (!writer.open(options.output, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }
    if (!check_report_location(source, options, error)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }

    carve::Options carve_options;
    carve_options.start_offset = 0;
    carve_options.length = source.extent_size();
    carve_options.max_files = options.max_files;
    carve_options.max_file_size = options.max_file_size;
    const bool interactive = console::stderr_is_console();
    carve_options.progress = [interactive](uint64_t done, uint64_t total) {
        if (interactive && total != 0) {
            wchar_t line[128];
            std::swprintf(line, sizeof(line) / sizeof(line[0]),
                          L"\rCarving: %llu%%",
                          static_cast<unsigned long long>(done * 100 / total));
            console::write_err(line);
        }
        return true;
    };

    std::vector<carve::CarvedFile> files;
    carve::Stats carve_stats;
    std::vector<std::string> warnings;
    if (!carve::scan(source.reader(), carve_options, files, carve_stats, error,
                     warnings)) {
        console::write_err(L"error: " + utf::widen(error) + L"\n");
        return 1;
    }
    if (interactive) {
        console::write_err(L"\r");
    }
    print_warnings(warnings);

    for (const carve::CarvedFile& file : files) {
        console::write_out(L"[carved] " + utf::widen(file.format) + L" at " +
                           format_offset(source.base_offset() + file.offset) + L", " +
                           format_bytes(file.size) +
                           (file.truncated ? L" (truncated)" : L"") + L"\n");
    }

    recovery::Stats stats;
    std::vector<recovery::Record> records;
    recovery::recover_carved(source.reader(), files, writer, records, stats);

    console::write_out(L"\nCarved files: " + std::to_wstring(files.size()) +
                       L", written: " + std::to_wstring(stats.files_recovered) +
                       L", partial: " + std::to_wstring(stats.files_partial) +
                       L", bytes: " + format_bytes(stats.bytes_written) + L"\n");
    console::write_out(L"Output: " + writer.root() + L"\n");

    if (!options.report.empty()) {
        recovery::ReportMetadata metadata;
        metadata.source = source_label(source, options);
        metadata.filesystem = source.probe().name;
        metadata.mode = "carve";
        metadata.build = DISKRECO_BUILD_LABEL;
        metadata.partition = source.partition();
        recovery::ReportSummary summary;
        summary.entries_found = files.size();
        summary.files_recovered = stats.files_recovered;
        summary.files_partial = stats.files_partial;
        summary.files_skipped = stats.files_skipped;
        summary.bytes_written = stats.bytes_written;
        std::string report_error;
        if (!recovery::write_json_report(options.report, metadata, records, summary,
                                         report_error)) {
            console::write_err(L"error: " + utf::widen(report_error) + L"\n");
            return 1;
        }
        console::write_out(L"Report: " + options.report + L"\n");
    }
    return 0;
}

}  // namespace

int run(const Options& options) {
    if (options.command == "info") {
        return command_info(options);
    }
    if (options.command == "scan") {
        return command_scan(options);
    }
    if (options.command == "recover") {
        return command_recover(options);
    }
    if (options.command == "carve") {
        return command_carve(options);
    }
    return 1;
}

}  // namespace diskreco::cli
