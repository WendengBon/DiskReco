// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// FAT12/16/32 BIOS parameter block parsing.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace diskreco::fat {

enum class FatType { Fat12, Fat16, Fat32 };

struct BootSector {
    uint16_t bytes_per_sector = 0;
    uint8_t sectors_per_cluster = 0;
    uint16_t reserved_sectors = 0;
    uint8_t fat_count = 0;
    uint16_t root_entry_count = 0;
    uint16_t total_sectors16 = 0;
    uint32_t total_sectors32 = 0;
    uint16_t fat_size16 = 0;
    uint32_t fat_size32 = 0;
    uint32_t root_cluster = 0;
    uint16_t fs_info_sector = 0;
    uint8_t media_descriptor = 0;
    uint32_t hidden_sectors = 0;
    FatType type = FatType::Fat16;

    uint64_t cluster_size() const {
        return static_cast<uint64_t>(bytes_per_sector) *
               static_cast<uint64_t>(sectors_per_cluster);
    }
    uint64_t total_sectors() const {
        return total_sectors16 != 0 ? total_sectors16 : total_sectors32;
    }
    uint64_t fat_size_sectors() const {
        return fat_size16 != 0 ? fat_size16 : fat_size32;
    }
    uint64_t fat_start_sector() const { return reserved_sectors; }
    uint64_t root_dir_sectors() const;
    uint64_t root_dir_start_sector() const;
    uint64_t first_data_sector() const;
    uint64_t data_sectors() const;
    uint64_t cluster_count() const;
    uint32_t max_cluster() const {
        return static_cast<uint32_t>(cluster_count() + 1);
    }
    bool fat32() const { return type == FatType::Fat32; }
};

bool looks_like_fat(const uint8_t* data, size_t length);
bool parse_boot_sector(const uint8_t* data, size_t length, BootSector& out,
                       std::string& error);

const char* fat_type_name(FatType type);

bool valid_cluster(const BootSector& boot, uint32_t cluster);

// Byte offset of the first byte of `cluster` from the start of the volume.
bool cluster_offset(const BootSector& boot, uint32_t cluster, uint64_t& offset);

}  // namespace diskreco::fat
