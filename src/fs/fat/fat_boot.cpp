// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/fat/fat_boot.h"

#include "core/bytes.h"
#include "core/checked.h"

#include <cstring>

namespace diskreco::fat {
namespace {

constexpr size_t kBootSectorSize = 512;

bool plausible_jump(const uint8_t* data) {
    // 0xEB xx 0x90 (short jump + NOP) or 0xE9 xx xx (near jump).
    return data[0] == 0xEB || data[0] == 0xE9;
}

}  // namespace

uint64_t BootSector::root_dir_sectors() const {
    const uint64_t bytes = static_cast<uint64_t>(root_entry_count) * 32;
    return (bytes + bytes_per_sector - 1) / bytes_per_sector;
}

uint64_t BootSector::root_dir_start_sector() const {
    return reserved_sectors + static_cast<uint64_t>(fat_count) * fat_size_sectors();
}

uint64_t BootSector::first_data_sector() const {
    return root_dir_start_sector() + root_dir_sectors();
}

uint64_t BootSector::data_sectors() const {
    const uint64_t overhead = first_data_sector();
    const uint64_t total = total_sectors();
    return total > overhead ? total - overhead : 0;
}

uint64_t BootSector::cluster_count() const {
    return data_sectors() / sectors_per_cluster;
}

const char* fat_type_name(FatType type) {
    switch (type) {
        case FatType::Fat12: return "FAT12";
        case FatType::Fat16: return "FAT16";
        case FatType::Fat32: return "FAT32";
    }
    return "FAT";
}

bool looks_like_fat(const uint8_t* data, size_t length) {
    if (data == nullptr || length < kBootSectorSize || !plausible_jump(data)) {
        return false;
    }
    if (data[510] != 0x55 || data[511] != 0xAA) {
        return false;
    }
    return std::memcmp(data + 54, "FAT", 3) == 0 ||
           std::memcmp(data + 82, "FAT", 3) == 0;
}

bool parse_boot_sector(const uint8_t* data, size_t length, BootSector& out,
                       std::string& error) {
    if (data == nullptr || length < kBootSectorSize) {
        error = "FAT boot sector is shorter than 512 bytes";
        return false;
    }
    if (!plausible_jump(data)) {
        error = "missing x86 jump instruction at the start of the boot sector";
        return false;
    }
    if (data[510] != 0x55 || data[511] != 0xAA) {
        error = "missing 0x55AA signature in FAT boot sector";
        return false;
    }

    BootSector boot;
    boot.bytes_per_sector = bytes::le16(data + 0x0B);
    boot.sectors_per_cluster = data[0x0D];
    boot.reserved_sectors = bytes::le16(data + 0x0E);
    boot.fat_count = data[0x10];
    boot.root_entry_count = bytes::le16(data + 0x11);
    boot.total_sectors16 = bytes::le16(data + 0x13);
    boot.media_descriptor = data[0x15];
    boot.fat_size16 = bytes::le16(data + 0x16);
    boot.hidden_sectors = bytes::le32(data + 0x1C);
    boot.total_sectors32 = bytes::le32(data + 0x20);
    boot.fat_size32 = bytes::le32(data + 0x24);
    boot.root_cluster = bytes::le32(data + 0x2C);
    boot.fs_info_sector = bytes::le16(data + 0x30);

    if (boot.bytes_per_sector < 512 || boot.bytes_per_sector > 4096 ||
        !bytes::is_power_of_two(boot.bytes_per_sector)) {
        error = "invalid FAT sector size";
        return false;
    }
    if (boot.sectors_per_cluster == 0 ||
        !bytes::is_power_of_two(boot.sectors_per_cluster) ||
        boot.sectors_per_cluster > 128) {
        error = "invalid FAT sectors-per-cluster value";
        return false;
    }
    if (boot.reserved_sectors == 0) {
        error = "FAT reserved sector count is zero";
        return false;
    }
    if (boot.fat_count == 0 || boot.fat_count > 4) {
        error = "invalid FAT count";
        return false;
    }
    if (boot.total_sectors() == 0) {
        error = "FAT volume reports zero sectors";
        return false;
    }

    const uint64_t fat_size = boot.fat_size_sectors();
    if (fat_size == 0) {
        error = "FAT size is zero";
        return false;
    }
    const uint64_t overhead = static_cast<uint64_t>(boot.reserved_sectors) +
                              static_cast<uint64_t>(boot.fat_count) * fat_size +
                              boot.root_dir_sectors();
    if (overhead >= boot.total_sectors()) {
        error = "FAT metadata is larger than the volume";
        return false;
    }
    const uint64_t clusters = boot.cluster_count();
    if (clusters == 0) {
        error = "FAT volume has no data clusters";
        return false;
    }

    // Microsoft's cluster-count thresholds.  The BPB's own FAT size fields are
    // not reliable enough on their own: damaged media often has mismatched
    // FAT16/FAT32 fields.
    if (clusters < 4085) {
        boot.type = FatType::Fat12;
    } else if (clusters < 65525) {
        boot.type = FatType::Fat16;
    } else {
        boot.type = FatType::Fat32;
    }

    if (boot.type == FatType::Fat32) {
        if (boot.root_entry_count != 0 || boot.fat_size16 != 0 ||
            boot.fat_size32 == 0 || boot.root_cluster < 2) {
            error = "inconsistent FAT32 boot sector";
            return false;
        }
        if (boot.root_cluster > clusters + 1) {
            error = "FAT32 root cluster is outside the data area";
            return false;
        }
    } else {
        if (boot.root_entry_count == 0) {
            error = "FAT12/16 volume has no root directory entries";
            return false;
        }
        if (boot.fat_size16 == 0) {
            error = "FAT12/16 volume has no 16-bit FAT size";
            return false;
        }
    }

    if (clusters > 0x0FFFFFF5ull) {
        error = "FAT cluster count exceeds the FAT32 maximum";
        return false;
    }

    out = boot;
    return true;
}

bool valid_cluster(const BootSector& boot, uint32_t cluster) {
    return cluster >= 2 && cluster <= boot.max_cluster();
}

bool cluster_offset(const BootSector& boot, uint32_t cluster, uint64_t& offset) {
    if (!valid_cluster(boot, cluster)) {
        return false;
    }
    uint64_t sector = 0;
    if (!checked::add(boot.first_data_sector(),
                      static_cast<uint64_t>(cluster - 2) * boot.sectors_per_cluster,
                      sector)) {
        return false;
    }
    return checked::mul(sector, boot.bytes_per_sector, offset);
}

}  // namespace diskreco::fat
