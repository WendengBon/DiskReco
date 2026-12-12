// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "recovery/recover.h"

#include "platform/utf.h"

#include <algorithm>
#include <memory>

namespace diskreco::recovery {
namespace {

constexpr size_t kRecoveryChunk = 1024 * 1024;

std::string combine_issue(const std::string& base, const std::string& extra) {
    if (base.empty()) {
        return extra;
    }
    if (extra.empty()) {
        return base;
    }
    return base + "; " + extra;
}

void mark_skipped(std::vector<Record>& records, Record record,
                  const std::string& issue, Stats& stats) {
    record.status = "skipped";
    record.issue = issue;
    records.push_back(std::move(record));
    ++stats.files_skipped;
}

// FAT32 clears the high 16 bits of the first cluster when a file is deleted.
// Low 16 bits are the high-confidence answer; when they do not look like the
// expected file type, --fat32-deep tests bounded high-word candidates and
// accepts only one whose first cluster matches the extension signature.
uint32_t choose_fat_first_cluster(fat::Volume& volume,
                                  const fat::DeletedEntry& entry, bool deep,
                                  std::string& issue) {
    const uint32_t low = entry.first_cluster & 0xFFFF;
    if (!entry.high_word_missing || !deep || entry.size == 0 || low < 2) {
        return entry.first_cluster;
    }

    const uint32_t max_cluster = volume.max_cluster();
    const uint64_t cluster_size = volume.cluster_size();
    const uint64_t needed =
        (static_cast<uint64_t>(entry.size) + cluster_size - 1) / cluster_size;
    const size_t head_length = static_cast<size_t>(
        std::min<uint64_t>(cluster_size, entry.size));

    auto matches = [&](uint32_t cluster) {
        if (cluster < 2 || cluster > max_cluster ||
            static_cast<uint64_t>(cluster) + needed - 1 > max_cluster) {
            return false;
        }
        std::vector<uint8_t> cluster_data;
        std::string read_error;
        if (!volume.read_cluster(cluster, cluster_data, read_error)) {
            return false;
        }
        return fat::content_matches_extension(entry.name, cluster_data.data(),
                                              head_length);
    };

    if (matches(low)) {
        return low;
    }

    const uint32_t max_high = max_cluster >> 16;
    const uint32_t limit = std::min<uint32_t>(max_high, 256);
    for (uint32_t high = 1; high <= limit; ++high) {
        const uint32_t candidate = low | (high << 16);
        if (matches(candidate)) {
            issue = combine_issue(
                issue,
                "FAT32 high 16 cluster bits reconstructed by content signature "
                "(low confidence; verify the output)");
            return candidate;
        }
    }
    return low;
}

}  // namespace

bool recover_ntfs(const ntfs::Volume& volume,
                  const std::vector<ntfs::DeletedEntry>& entries, Writer& writer,
                  std::vector<Record>& records, Stats& stats) {
    for (const ntfs::DeletedEntry& entry : entries) {
        Record record;
        record.category = "ntfs";
        record.source_path = entry.path;
        record.size = entry.size;

        if (entry.directory) {
            std::wstring actual;
            std::string error;
            if (!writer.ensure_directory(entry.path, actual, error)) {
                mark_skipped(records, std::move(record), error, stats);
                continue;
            }
            record.output_path = actual;
            record.status = "created";
            records.push_back(std::move(record));
            ++stats.directories_created;
            continue;
        }

        if (!entry.recoverable) {
            mark_skipped(records, std::move(record), entry.issue, stats);
            continue;
        }

        FileHandle file;
        std::wstring actual;
        std::string error;
        if (!writer.create_file(entry.path, file, actual, error)) {
            mark_skipped(records, std::move(record), error, stats);
            continue;
        }
        record.output_path = actual;

        bool partial = entry.partial;
        std::string issue = entry.issue;
        uint64_t written = 0;
        uint64_t offset = 0;
        std::vector<uint8_t> buffer;
        while (offset < entry.size) {
            const size_t chunk = static_cast<size_t>(
                std::min<uint64_t>(kRecoveryChunk, entry.size - offset));
            std::string read_error;
            if (!volume.read_stream(entry.data, offset, chunk, buffer, read_error)) {
                partial = true;
                issue = combine_issue(issue, read_error);
                break;
            }
            if (!file.write(buffer.data(), buffer.size(), error)) {
                partial = true;
                issue = combine_issue(issue, error);
                break;
            }
            offset += chunk;
            written += chunk;
        }

        if (offset < entry.size && entry.size != 0) {
            partial = true;
            if (issue.empty()) {
                issue = "recovered fewer bytes than the recorded file size";
            }
        }

        file.close();
        if (written != 0 || entry.size == 0) {
            record.status = partial ? "partial" : "recovered";
            record.issue = issue;
            records.push_back(std::move(record));
            stats.bytes_written += written;
            if (partial) {
                ++stats.files_partial;
            } else {
                ++stats.files_recovered;
            }
        } else {
            if (!actual.empty()) {
                ::DeleteFileW(actual.c_str());
            }
            mark_skipped(records, std::move(record),
                         issue.empty() ? "no data could be read" : issue, stats);
        }
    }
    return true;
}

bool recover_fat(fat::Volume& volume, const std::vector<fat::DeletedEntry>& entries,
                 Writer& writer, std::vector<Record>& records, Stats& stats,
                 bool fat32_deep) {
    for (const fat::DeletedEntry& entry : entries) {
        Record record;
        record.category = "fat";
        record.source_path = entry.path;
        record.size = entry.size;

        if (entry.directory) {
            std::wstring actual;
            std::string error;
            if (!writer.ensure_directory(entry.path, actual, error)) {
                mark_skipped(records, std::move(record), error, stats);
                continue;
            }
            record.output_path = actual;
            record.status = "created";
            records.push_back(std::move(record));
            ++stats.directories_created;
            continue;
        }

        if (!entry.recoverable) {
            mark_skipped(records, std::move(record), entry.issue, stats);
            continue;
        }

        fat::DirEntry dir_entry;
        dir_entry.size = entry.size;

        fat::FileLocation location;
        std::string error;
        bool partial = entry.partial;
        std::string issue = entry.issue;
        dir_entry.first_cluster =
            choose_fat_first_cluster(volume, entry, fat32_deep, issue);
        if (entry.size != 0) {
            if (!volume.locate_file(dir_entry, location, error)) {
                mark_skipped(records, std::move(record), error, stats);
                continue;
            }
            if (location.truncated) {
                partial = true;
                issue = combine_issue(issue, "cluster chain is shorter than the file size");
            }
            if (location.contiguous_assumed) {
                issue = combine_issue(issue, "FAT chain was cleared; assumed contiguous clusters");
            }
        }

        FileHandle file;
        std::wstring actual;
        if (!writer.create_file(entry.path, file, actual, error)) {
            mark_skipped(records, std::move(record), error, stats);
            continue;
        }
        record.output_path = actual;

        uint64_t written = 0;
        uint64_t offset = 0;
        std::vector<uint8_t> buffer;
        while (offset < entry.size) {
            const size_t chunk = static_cast<size_t>(
                std::min<uint64_t>(kRecoveryChunk, entry.size - offset));
            std::string read_error;
            if (!volume.read_location(dir_entry, location, offset, chunk, buffer,
                                      read_error)) {
                partial = true;
                issue = combine_issue(issue, read_error);
                break;
            }
            if (!file.write(buffer.data(), buffer.size(), error)) {
                partial = true;
                issue = combine_issue(issue, error);
                break;
            }
            offset += chunk;
            written += chunk;
        }

        if (offset < entry.size) {
            partial = true;
        }

        file.close();
        record.status = partial ? "partial" : "recovered";
        record.issue = issue;
        records.push_back(std::move(record));
        stats.bytes_written += written;
        if (partial) {
            ++stats.files_partial;
        } else {
            ++stats.files_recovered;
        }
    }
    return true;
}

bool recover_carved(BlockReader& reader, const std::vector<carve::CarvedFile>& files,
                    Writer& writer, std::vector<Record>& records, Stats& stats) {
    std::vector<uint8_t> buffer;
    for (const carve::CarvedFile& carved : files) {
        Record record;
        record.category = "carved";
        record.size = carved.size;
        record.source_path = L"carved offset " + std::to_wstring(carved.offset);
        record.issue = carved.truncated ? "no end marker; content may be truncated" : "";

        const std::wstring name = L"carved_" + std::to_wstring(carved.offset) + L"_" +
                                  std::wstring(carved.format.begin(), carved.format.end()) +
                                  L"." + std::wstring(carved.extension.begin(),
                                                      carved.extension.end());
        FileHandle file;
        std::wstring actual;
        std::string error;
        if (!writer.create_file(name, file, actual, error)) {
            mark_skipped(records, std::move(record), error, stats);
            continue;
        }
        record.output_path = actual;

        uint64_t written = 0;
        bool failed = false;
        while (written < carved.size) {
            const size_t chunk = static_cast<size_t>(
                std::min<uint64_t>(kRecoveryChunk, carved.size - written));
            buffer.resize(chunk);
            std::string read_error;
            if (!reader.read(carved.offset + written, buffer.data(), chunk, read_error)) {
                record.issue = combine_issue(record.issue, read_error);
                failed = true;
                break;
            }
            if (!file.write(buffer.data(), chunk, error)) {
                record.issue = combine_issue(record.issue, error);
                failed = true;
                break;
            }
            written += chunk;
        }
        file.close();

        const bool partial = carved.truncated || failed;
        record.status = partial ? "partial" : "recovered";
        records.push_back(std::move(record));
        stats.bytes_written += written;
        if (partial) {
            ++stats.files_partial;
        } else {
            ++stats.files_recovered;
        }
    }
    return true;
}

}  // namespace diskreco::recovery
