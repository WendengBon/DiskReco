// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// NTFS 3.1 boot sector (the format used by Windows XP, Vista, 7 and later).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace diskreco::ntfs {

constexpr uint32_t kFileMagic = 0x454C4946;  // "FILE"

struct BootSector {
    uint16_t bytes_per_sector = 0;
    uint8_t sectors_per_cluster = 0;
    uint64_t total_sectors = 0;
    uint64_t mft_lcn = 0;
    uint64_t mft_mirror_lcn = 0;
    int8_t clusters_per_record = 0;
    int8_t clusters_per_index_buffer = 0;
    uint64_t volume_serial = 0;
    uint16_t major_version = 0;
    uint16_t minor_version = 0;

    uint64_t cluster_size() const {
        return static_cast<uint64_t>(bytes_per_sector) *
               static_cast<uint64_t>(sectors_per_cluster);
    }
    uint32_t file_record_size() const;
    uint64_t cluster_count() const {
        return total_sectors / sectors_per_cluster;
    }
    uint64_t mft_byte_offset() const {
        return mft_lcn * cluster_size();
    }
};

bool parse_boot_sector(const uint8_t* data, size_t length, BootSector& out,
                       std::string& error);

bool looks_like_ntfs(const uint8_t* data, size_t length);

}  // namespace diskreco::ntfs
