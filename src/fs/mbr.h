// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// MBR and extended-partition (EBR) parsing.  GPT is detected and reported but
// not parsed: DiskReco targets the MBR-era media that Windows XP can boot from.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "fs/block_reader.h"

namespace diskreco {

struct MbrPartition {
    uint8_t slot = 0;           // 0..3 inside its table
    uint8_t type = 0;           // MBR partition type byte
    bool bootable = false;
    bool logical = false;       // located through an EBR
    uint32_t table_lba = 0;     // LBA of the sector containing this entry
    uint32_t start_lba = 0;     // absolute start LBA
    uint32_t sector_count = 0;
};

struct MbrInfo {
    bool signature_ok = false;
    bool protective_gpt = false;
    uint32_t disk_signature = 0;
    std::vector<MbrPartition> partitions;
    std::vector<std::string> warnings;
};

bool parse_mbr_sector(const uint8_t* sector, size_t length, MbrInfo& info,
                      std::string& error);

// Reads the MBR and, when present, walks the extended partition chain.
bool read_mbr(BlockReader& reader, MbrInfo& info, std::string& error);

// Human-readable name for common MBR partition type bytes.
std::string partition_type_name(uint8_t type);

bool is_extended_type(uint8_t type);

}  // namespace diskreco
