// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/ntfs/ntfs_boot.h"

#include "core/bytes.h"

#include <cstring>

namespace diskreco::ntfs {
namespace {

constexpr size_t kBootSectorSize = 512;

}  // namespace

uint32_t BootSector::file_record_size() const {
    if (clusters_per_record == 0) {
        return 0;
    }
    if (clusters_per_record > 0) {
        const uint64_t size = cluster_size() *
                              static_cast<uint64_t>(clusters_per_record);
        if (size > UINT32_MAX) {
            return 0;
        }
        return static_cast<uint32_t>(size);
    }
    const int shift = -static_cast<int>(clusters_per_record);
    if (shift >= 31) {
        return 0;
    }
    return uint32_t{1} << shift;
}

bool looks_like_ntfs(const uint8_t* data, size_t length) {
    return data != nullptr && length >= kBootSectorSize &&
           std::memcmp(data + 3, "NTFS    ", 8) == 0 &&
           data[510] == 0x55 && data[511] == 0xAA;
}

bool parse_boot_sector(const uint8_t* data, size_t length, BootSector& out,
                       std::string& error) {
    if (data == nullptr || length < kBootSectorSize) {
        error = "NTFS boot sector is shorter than 512 bytes";
        return false;
    }
    if (std::memcmp(data + 3, "NTFS    ", 8) != 0) {
        error = "missing NTFS OEM identifier";
        return false;
    }
    if (data[510] != 0x55 || data[511] != 0xAA) {
        error = "missing 0x55AA signature in NTFS boot sector";
        return false;
    }

    BootSector boot;
    boot.bytes_per_sector = bytes::le16(data + 0x0B);
    boot.sectors_per_cluster = data[0x0D];
    boot.total_sectors = bytes::le64(data + 0x28);
    boot.mft_lcn = bytes::le64(data + 0x30);
    boot.mft_mirror_lcn = bytes::le64(data + 0x38);
    boot.clusters_per_record = static_cast<int8_t>(data[0x40]);
    boot.clusters_per_index_buffer = static_cast<int8_t>(data[0x44]);
    boot.volume_serial = bytes::le64(data + 0x48);
    boot.major_version = data[0x50];
    boot.minor_version = data[0x51];

    if (boot.bytes_per_sector < 512 || boot.bytes_per_sector > 4096 ||
        !bytes::is_power_of_two(boot.bytes_per_sector)) {
        error = "invalid NTFS sector size";
        return false;
    }
    if (boot.sectors_per_cluster == 0 ||
        !bytes::is_power_of_two(boot.sectors_per_cluster) ||
        boot.sectors_per_cluster > 0x80) {
        error = "invalid NTFS sectors-per-cluster value";
        return false;
    }
    if (boot.total_sectors == 0) {
        error = "NTFS volume reports zero sectors";
        return false;
    }
    if (boot.mft_lcn >= boot.cluster_count()) {
        error = "NTFS MFT location lies outside the volume";
        return false;
    }

    const uint32_t record_size = boot.file_record_size();
    if (record_size < 512 || record_size > 65536 ||
        !bytes::is_power_of_two(record_size)) {
        error = "invalid NTFS file record size";
        return false;
    }
    if (boot.cluster_size() > 2 * 1024 * 1024) {
        error = "NTFS cluster size is implausibly large";
        return false;
    }

    out = boot;
    return true;
}

}  // namespace diskreco::ntfs
