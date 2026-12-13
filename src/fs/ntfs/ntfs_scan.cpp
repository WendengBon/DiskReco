// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/ntfs/ntfs_scan.h"

#include "core/checked.h"

#include <algorithm>
#include <set>

namespace diskreco::ntfs {
namespace {

constexpr uint64_t kRootRecord = 5;
constexpr uint64_t kProgressInterval = 1024;
constexpr uint64_t kMaxConsecutiveReadFailures = 512;

std::wstring make_orphan(uint64_t record) {
    return L"?orphan-" + std::to_wstring(record);
}

std::wstring sanitize_for_display(const std::wstring& text) {
    std::wstring out = text;
    for (wchar_t& c : out) {
        if (c < 0x20 || c == 0x7F) {
            c = L'?';
        }
    }
    if (out.empty()) {
        out = L"?unnamed";
    }
    return out;
}

bool read_name_of(const Volume& volume, uint64_t record_index, FileName& out,
                  bool& found, std::string& error) {
    found = false;
    if (record_index == kRootRecord || record_index == 0) {
        return true;
    }
    FileRecord parent;
    if (!volume.read_record(record_index, parent, error)) {
        return false;
    }
    const FileName* name = parent.best_name();
    if (name != nullptr) {
        out = *name;
        found = true;
    }
    return true;
}

}  // namespace

std::wstring resolve_path(const Volume& volume, uint64_t record_index,
                          const FileName& name, uint32_t max_depth) {
    std::vector<std::wstring> components;
    components.push_back(sanitize_for_display(name.name));

    std::set<uint64_t> seen;
    seen.insert(record_index);

    uint64_t parent = name.parent_record;
    uint32_t depth = 0;
    for (; depth < max_depth && parent != 0 && parent != kRootRecord; ++depth) {
        if (!seen.insert(parent).second) {
            components.push_back(L"?cycle-" + std::to_wstring(parent));
            break;
        }

        FileName parent_name;
        bool found = false;
        std::string ignored;
        if (!read_name_of(volume, parent, parent_name, found, ignored)) {
            components.push_back(make_orphan(parent));
            break;
        }
        if (!found) {
            components.push_back(make_orphan(parent));
            break;
        }
        components.push_back(sanitize_for_display(parent_name.name));
        parent = parent_name.parent_record;
    }
    if (depth == max_depth && parent != 0 && parent != kRootRecord) {
        components.push_back(L"?depth-limit");
    }

    std::wstring path;
    path.push_back(L'\\');
    for (size_t i = components.size(); i-- > 0;) {
        path += components[i];
        if (i != 0) {
            path.push_back(L'\\');
        }
    }
    return path;
}

bool scan_deleted(const Volume& volume, const ScanOptions& options,
                  std::vector<DeletedEntry>& entries, ScanStats& stats,
                  std::string& error, std::vector<std::string>& warnings) {
    entries.clear();
    stats = ScanStats{};

    const uint64_t total = volume.record_count();
    uint64_t start = std::min(options.start_record, total);
    uint64_t end = total;
    if (options.max_records != 0 && options.max_records < total - start) {
        end = start + options.max_records;
        stats.stopped_early = true;
    }
    stats.records_scanned = end - start;

    uint64_t consecutive_failures = 0;
    for (uint64_t index = start; index < end; ++index) {
        if (options.progress != nullptr &&
            ((index - start) % kProgressInterval == 0)) {
            if (!options.progress(index - start, end - start)) {
                stats.cancelled = true;
                break;
            }
        }

        FileRecord record;
        std::string record_error;
        bool empty_slot = false;
        if (!volume.read_record(index, record, record_error, &empty_slot)) {
            if (empty_slot) {
                ++stats.empty_slots;
                // Preallocated/zeroed slots are normal on NTFS. They are not
                // corruption and must not trip the consecutive-failure guard.
                continue;
            }
            ++stats.corrupt_records;
            ++consecutive_failures;
            if (consecutive_failures > kMaxConsecutiveReadFailures) {
                error = "too many consecutive unreadable $MFT records near index " +
                        std::to_string(index) + ": " + record_error;
                return false;
            }
            continue;
        }
        consecutive_failures = 0;

        if (record.is_extension) {
            ++stats.extension_records;
            continue;
        }
        if (record.in_use) {
            ++stats.records_in_use;
            continue;
        }

        ++stats.records_deleted;

        const FileName* name = record.best_name();
        if (name == nullptr || name->name.empty()) {
            continue;
        }
        if (record.directory && !options.include_directories) {
            continue;
        }

        DeletedEntry entry;
        entry.record_index = record.index;
        entry.sequence = record.sequence;
        entry.directory = record.directory;
        entry.name = name->name;
        entry.parent_record = name->parent_record;
        entry.path = resolve_path(volume, record.index, *name);

        if (record.directory) {
            entry.size = 0;
            entry.recoverable = true;
            entries.push_back(std::move(entry));
            ++stats.entries_reported;
            continue;
        }

        const DataStream* stream = record.unnamed_data();
        if (stream == nullptr) {
            entry.size = 0;
            entry.recoverable = true;
            entry.issue = "no unnamed $DATA stream; recovering an empty file";
            entries.push_back(std::move(entry));
            ++stats.entries_reported;
            continue;
        }

        entry.data = *stream;
        uint64_t size = stream->resident ? stream->resident_data.size()
                                         : stream->real_size;
        if (size == 0 && name->real_size != 0) {
            size = name->real_size;
        }
        entry.size = size;

        if (stream->encrypted()) {
            entry.recoverable = false;
            entry.issue = "encrypted $DATA stream (EFS); DiskReco never bypasses encryption";
        } else if (stream->compressed()) {
            entry.recoverable = false;
            entry.issue = "compressed $DATA stream; compression units are not implemented";
        } else if (!stream->resident && stream->runs.empty() && size != 0) {
            entry.recoverable = false;
            entry.issue = "runlist is empty; file content location is unknown";
        } else if (!stream->resident && !stream->runs_complete) {
            entry.partial = true;
            entry.issue = "runlist is truncated; output may be incomplete";
        }

        if (!stream->resident && entry.recoverable) {
            const uint64_t covered =
                total_clusters(stream->runs) * volume.boot().cluster_size();
            if (covered < size) {
                entry.partial = true;
                if (entry.issue.empty()) {
                    entry.issue = "runlist covers fewer bytes than the file size; "
                                  "output may be incomplete";
                }
            }
        }

        entry.data.real_size = size;
        entries.push_back(std::move(entry));
        ++stats.entries_reported;
    }

    if (options.progress != nullptr && !stats.cancelled) {
        options.progress(end - start, end - start);
    }
    if (stats.empty_slots != 0) {
        warnings.push_back("Skipped " + std::to_string(stats.empty_slots) +
                           " empty, unallocated $MFT slot(s) (normal on NTFS).");
    }
    if (stats.corrupt_records != 0) {
        warnings.push_back("Skipped " + std::to_string(stats.corrupt_records) +
                           " unreadable or corrupt $MFT record(s).");
    }
    if (stats.extension_records != 0) {
        warnings.push_back("Ignored " + std::to_string(stats.extension_records) +
                           " extension record(s); their base records were scanned.");
    }
    return true;
}

}  // namespace diskreco::ntfs
