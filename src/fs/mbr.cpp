// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/mbr.h"

#include "core/bytes.h"
#include "core/checked.h"

#include <cstdio>
#include <set>

namespace diskreco {
namespace {

constexpr size_t kSectorSize = 512;
constexpr size_t kTableOffset = 446;
constexpr size_t kEntrySize = 16;
constexpr size_t kEntryCount = 4;
constexpr size_t kMaxLogicalPartitions = 128;

bool read_entry(const uint8_t* sector, size_t index, MbrPartition& out,
                std::string& error) {
    const uint8_t* entry = sector + kTableOffset + index * kEntrySize;
    const uint8_t status = entry[0];
    if (status != 0x00 && status != 0x80) {
        error = "invalid partition entry status byte";
        return false;
    }
    out.slot = static_cast<uint8_t>(index);
    out.bootable = status == 0x80;
    out.type = entry[4];
    out.start_lba = bytes::le32(entry + 8);
    out.sector_count = bytes::le32(entry + 12);
    return true;
}

bool valid_signature(const uint8_t* sector) {
    return sector[510] == 0x55 && sector[511] == 0xAA;
}

}  // namespace

bool is_extended_type(uint8_t type) {
    return type == 0x05 || type == 0x0F || type == 0x85;
}

std::string partition_type_name(uint8_t type) {
    switch (type) {
        case 0x00: return "empty";
        case 0x01: return "FAT12";
        case 0x04: return "FAT16 <32M";
        case 0x05: return "extended (CHS)";
        case 0x06: return "FAT16";
        case 0x07: return "NTFS/exFAT";
        case 0x0B: return "FAT32 (CHS)";
        case 0x0C: return "FAT32 (LBA)";
        case 0x0E: return "FAT16 (LBA)";
        case 0x0F: return "extended (LBA)";
        case 0x27: return "Windows RE";
        case 0x42: return "dynamic disk";
        case 0x82: return "Linux swap";
        case 0x83: return "Linux";
        case 0x85: return "Linux extended";
        case 0x8E: return "Linux LVM";
        case 0xA5: return "FreeBSD";
        case 0xAF: return "HFS+";
        case 0xEE: return "GPT protective";
        case 0xEF: return "EFI system";
        default: break;
    }
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "type 0x%02X", type);
    return buffer;
}

bool parse_mbr_sector(const uint8_t* sector, size_t length, MbrInfo& info,
                      std::string& error) {
    if (sector == nullptr || length < kSectorSize) {
        error = "MBR sector is shorter than 512 bytes";
        return false;
    }
    info = MbrInfo{};
    info.signature_ok = valid_signature(sector);
    if (!info.signature_ok) {
        error = "missing 0x55AA boot signature";
        return false;
    }
    info.disk_signature = bytes::le32(sector + 440);

    for (size_t i = 0; i < kEntryCount; ++i) {
        MbrPartition partition;
        if (!read_entry(sector, i, partition, error)) {
            error = "partition table entry " + std::to_string(i) + ": " + error;
            return false;
        }
        if (partition.type == 0) {
            continue;
        }
        if (partition.type == 0xEE) {
            info.protective_gpt = true;
        }
        if (partition.start_lba == 0 || partition.sector_count == 0) {
            info.warnings.push_back("partition entry " + std::to_string(i + 1) +
                                    " has a zero start or length; ignored");
            continue;
        }
        info.partitions.push_back(partition);
    }

    if (info.protective_gpt) {
        info.warnings.push_back(
            "GPT protective MBR detected. DiskReco supports MBR partition tables only; "
            "GPT partition entries are not enumerated.");
    }
    return true;
}

bool read_mbr(BlockReader& reader, MbrInfo& info, std::string& error) {
    if (reader.size() < kSectorSize) {
        error = "source is smaller than one MBR sector";
        return false;
    }
    uint8_t sector[kSectorSize];
    if (!reader.read(0, sector, sizeof(sector), error)) {
        return false;
    }
    if (!parse_mbr_sector(sector, sizeof(sector), info, error)) {
        return false;
    }

    const uint64_t total_sectors = reader.size() / kSectorSize;
    std::vector<MbrPartition> primaries = info.partitions;
    std::set<uint32_t> visited_ebr;

    for (const MbrPartition& primary : primaries) {
        if (!is_extended_type(primary.type)) {
            continue;
        }

        uint32_t relative = 0;
        uint32_t logical_count = 0;
        while (logical_count < kMaxLogicalPartitions) {
            uint64_t absolute = 0;
            if (!checked::add(primary.start_lba, relative, absolute) ||
                absolute >= total_sectors) {
                info.warnings.push_back("extended partition chain leaves the disk; stopped");
                break;
            }
            if (!visited_ebr.insert(static_cast<uint32_t>(absolute)).second) {
                info.warnings.push_back("extended partition chain loops; stopped");
                break;
            }

            uint8_t ebr[kSectorSize];
            if (!reader.read(absolute * kSectorSize, ebr, sizeof(ebr), error)) {
                info.warnings.push_back("cannot read EBR at LBA " +
                                        std::to_string(absolute) + ": " + error);
                break;
            }
            if (!valid_signature(ebr)) {
                info.warnings.push_back("EBR at LBA " + std::to_string(absolute) +
                                        " has no 0x55AA signature; stopped");
                break;
            }

            MbrPartition logical;
            if (!read_entry(ebr, 0, logical, error)) {
                info.warnings.push_back("invalid EBR entry at LBA " +
                                        std::to_string(absolute));
                break;
            }
            if (logical.type != 0 && logical.sector_count != 0) {
                uint64_t start = 0;
                if (!checked::add(absolute, logical.start_lba, start) ||
                    start >= total_sectors) {
                    info.warnings.push_back("logical partition leaves the disk; ignored");
                } else {
                    logical.logical = true;
                    logical.table_lba = static_cast<uint32_t>(absolute);
                    logical.start_lba = static_cast<uint32_t>(start);
                    info.partitions.push_back(logical);
                    ++logical_count;
                }
            }

            MbrPartition link;
            if (!read_entry(ebr, 1, link, error) || link.type == 0) {
                break;
            }
            if (!is_extended_type(link.type) || link.start_lba == 0) {
                info.warnings.push_back("EBR link entry is not an extended partition; stopped");
                break;
            }
            relative = link.start_lba;
        }
        if (logical_count == kMaxLogicalPartitions) {
            info.warnings.push_back("logical partition limit reached; remaining entries ignored");
        }
    }

    return true;
}

}  // namespace diskreco
