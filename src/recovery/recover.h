// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Recovery drivers: turn scanned NTFS/FAT entries or carved candidates into
// files under a Writer.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "carve/carver.h"
#include "fs/block_reader.h"
#include "fs/fat/fat_scan.h"
#include "fs/ntfs/ntfs_scan.h"
#include "recovery/recovery_writer.h"

namespace diskreco::recovery {

struct Record {
    std::string category;  // "ntfs", "fat", "carved"
    std::wstring source_path;
    std::wstring output_path;
    uint64_t size = 0;
    std::string status;  // "recovered", "partial", "skipped", "created"
    std::string issue;
};

struct Stats {
    uint64_t files_recovered = 0;
    uint64_t files_partial = 0;
    uint64_t files_skipped = 0;
    uint64_t directories_created = 0;
    uint64_t bytes_written = 0;
};

bool recover_ntfs(const ntfs::Volume& volume,
                  const std::vector<ntfs::DeletedEntry>& entries, Writer& writer,
                  std::vector<Record>& records, Stats& stats);

bool recover_fat(fat::Volume& volume, const std::vector<fat::DeletedEntry>& entries,
                 Writer& writer, std::vector<Record>& records, Stats& stats,
                 bool fat32_deep = false);

bool recover_carved(BlockReader& reader, const std::vector<carve::CarvedFile>& files,
                    Writer& writer, std::vector<Record>& records, Stats& stats);

}  // namespace diskreco::recovery
