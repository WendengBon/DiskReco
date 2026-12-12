// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Walks FAT directories looking for entries whose first name byte is 0xE5.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fs/fat/fat_volume.h"

namespace diskreco::fat {

struct DeletedEntry {
    std::wstring path;
    std::wstring name;
    bool directory = false;
    uint32_t directory_cluster = 0;  // 0 for the root directory
    uint32_t first_cluster = 0;
    uint32_t raw_first_cluster = 0;
    uint32_t size = 0;
    bool high_word_missing = false;  // FAT32: upper 16 bits were zeroed on delete
    bool lfn_recovered = false;
    bool recoverable = true;
    bool partial = false;
    std::string issue;
};

struct ScanOptions {
    bool include_directories = false;
    uint32_t max_depth = 32;
};

struct ScanStats {
    uint64_t directories_visited = 0;
    uint64_t entries_examined = 0;
    uint64_t deleted_entries = 0;
    uint64_t entries_reported = 0;
    uint64_t loops_avoided = 0;
    bool cancelled = false;
};

bool scan_deleted(Volume& volume, const ScanOptions& options,
                  std::vector<DeletedEntry>& entries, ScanStats& stats,
                  std::string& error, std::vector<std::string>& warnings);

}  // namespace diskreco::fat
