// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// FAT directory entries, including long-file-name (VFAT) assembly.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diskreco::fat {

struct DirEntry {
    std::wstring name;       // long name when available, otherwise short name
    std::wstring short_name; // 8.3 name with the lost first character marked '_'
    uint8_t attributes = 0;
    bool deleted = false;
    bool directory = false;
    bool volume_label = false;
    bool lfn_recovered = false;
    bool high_word_missing = false;
    uint32_t first_cluster = 0;      // full 32-bit value from the entry
    uint32_t raw_first_cluster = 0;  // same value before FAT12/16 truncation
    uint32_t size = 0;
    size_t entry_offset = 0;         // offset of the 32-byte entry in the stream
};

bool parse_directory(const uint8_t* data, size_t length,
                     std::vector<DirEntry>& entries, std::string& error);

// VFAT short-name checksum used to associate long-name entries with their
// short entry.
uint8_t short_name_checksum(const uint8_t short_name[11]);

bool is_dot_entry(const DirEntry& entry);

}  // namespace diskreco::fat
