// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/fat/fat_scan.h"

#include "platform/utf.h"

#include <algorithm>
#include <set>

namespace diskreco::fat {
namespace {

std::wstring join_path(const std::wstring& prefix, const std::wstring& name) {
    if (prefix.empty() || prefix == L"\\") {
        return L"\\" + name;
    }
    return prefix + L"\\" + name;
}

bool walk_directory(Volume& volume, const std::vector<uint8_t>& directory_bytes,
                    const std::wstring& prefix, uint32_t directory_cluster,
                    uint32_t depth, const ScanOptions& options,
                    std::set<uint32_t>& visited_clusters,
                    std::vector<DeletedEntry>& entries, ScanStats& stats,
                    std::string& error, std::vector<std::string>& warnings,
                    uint64_t& loops) {
    ++stats.directories_visited;

    std::vector<DirEntry> dir_entries;
    if (!parse_directory(directory_bytes.data(), directory_bytes.size(), dir_entries,
                         error)) {
        warnings.push_back("Skipped an unreadable directory: " + error);
        return true;
    }

    for (const DirEntry& dir_entry : dir_entries) {
        if (dir_entry.volume_label || is_dot_entry(dir_entry)) {
            continue;
        }
        ++stats.entries_examined;

        if (!dir_entry.deleted) {
            if (dir_entry.directory) {
                if (!volume.valid_cluster(dir_entry.first_cluster)) {
                    continue;
                }
                if (!visited_clusters.insert(dir_entry.first_cluster).second) {
                    ++stats.loops_avoided;
                    continue;
                }
                if (depth < options.max_depth) {
                    std::vector<uint8_t> child;
                    std::string child_error;
                    if (volume.read_directory(dir_entry.first_cluster, child,
                                              child_error)) {
                        if (!walk_directory(volume, child,
                                            join_path(prefix, dir_entry.name),
                                            dir_entry.first_cluster, depth + 1,
                                            options, visited_clusters, entries, stats,
                                            error, warnings, loops)) {
                            return false;
                        }
                    } else {
                        warnings.push_back("Skipped directory '" +
                                           utf::narrow(dir_entry.name) + "': " +
                                           child_error);
                    }
                }
            }
            continue;
        }

        ++stats.deleted_entries;

        DeletedEntry entry;
        entry.directory = dir_entry.directory;
        entry.directory_cluster = directory_cluster;
        entry.raw_first_cluster = dir_entry.raw_first_cluster;
        entry.first_cluster = dir_entry.first_cluster;
        if (!volume.boot().fat32()) {
            entry.first_cluster = dir_entry.raw_first_cluster & 0xFFFF;
        }
        entry.size = dir_entry.size;
        entry.name = dir_entry.name;
        entry.path = join_path(prefix, dir_entry.name);
        entry.lfn_recovered = dir_entry.lfn_recovered;

        if (dir_entry.directory && !options.include_directories) {
            continue;
        }

        if (volume.boot().fat32() && volume.max_cluster() > 0xFFFF &&
            ((dir_entry.raw_first_cluster >> 16) == 0) &&
            ((dir_entry.raw_first_cluster & 0xFFFF) != 0)) {
            entry.high_word_missing = true;
            entry.issue =
                "FAT32 deleted-file first-cluster high word was cleared; low 16 bits "
                "are used and the recovered content should be verified";
        }

        if (dir_entry.directory) {
            if (!volume.valid_cluster(entry.first_cluster)) {
                entry.recoverable = false;
                entry.issue = "deleted directory has no valid cluster";
            }
        } else if (entry.size == 0) {
            entry.recoverable = true;
        } else if (!volume.valid_cluster(entry.first_cluster)) {
            entry.recoverable = false;
            entry.issue = "file has data but no valid first cluster";
        } else {
            const uint64_t cluster_size = volume.cluster_size();
            const uint64_t needed =
                (static_cast<uint64_t>(entry.size) + cluster_size - 1) / cluster_size;
            if (static_cast<uint64_t>(entry.first_cluster) + needed - 1 >
                volume.max_cluster()) {
                entry.recoverable = false;
                entry.issue = "recorded file size runs past the data area";
            }
        }

        entries.push_back(std::move(entry));
        ++stats.entries_reported;
    }

    return true;
}

}  // namespace

bool scan_deleted(Volume& volume, const ScanOptions& options,
                  std::vector<DeletedEntry>& entries, ScanStats& stats,
                  std::string& error, std::vector<std::string>& warnings) {
    entries.clear();
    stats = ScanStats{};
    error.clear();

    std::set<uint32_t> visited;
    if (volume.boot().fat32()) {
        visited.insert(volume.boot().root_cluster);
    }

    std::vector<uint8_t> root;
    if (!volume.read_root_directory(root, error)) {
        error = "cannot read the FAT root directory: " + error;
        return false;
    }

    uint64_t loops = 0;
    const bool ok = walk_directory(volume, root, L"\\", 0, 0, options, visited,
                                   entries, stats, error, warnings, loops);
    if (!ok) {
        return false;
    }
    if (stats.loops_avoided != 0) {
        warnings.push_back("Avoided " + std::to_string(stats.loops_avoided) +
                           " directory cluster loop(s).");
    }
    if (stats.entries_reported == 0) {
        // Not an error: freshly formatted media legitimately has no deleted files.
    }
    return true;
}

}  // namespace diskreco::fat
