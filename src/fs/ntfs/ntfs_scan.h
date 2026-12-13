// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Enumerates deleted NTFS file records and reconstructs their paths from the
// surviving $FILE_NAME parent references.  Deleted records are not reachable
// from the directory index, so the $MFT is scanned linearly.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fs/ntfs/ntfs_record.h"
#include "fs/ntfs/ntfs_volume.h"

namespace diskreco::ntfs {

struct DeletedEntry {
    uint64_t record_index = 0;
    uint16_t sequence = 0;
    bool directory = false;
    uint64_t size = 0;
    std::wstring name;
    std::wstring path;
    uint64_t parent_record = 0;
    bool recoverable = true;
    bool partial = false;
    std::string issue;
    DataStream data;
};

struct ScanOptions {
    bool include_directories = false;
    uint64_t start_record = 0;
    uint64_t max_records = 0;  // 0 = until the end of the MFT
    std::function<bool(uint64_t current, uint64_t total)> progress;
};

struct ScanStats {
    uint64_t records_scanned = 0;
    uint64_t records_in_use = 0;
    uint64_t records_deleted = 0;
    uint64_t corrupt_records = 0;
    uint64_t empty_slots = 0;  // zeroed, unallocated/preallocated MFT slots
    uint64_t extension_records = 0;
    uint64_t entries_reported = 0;
    bool cancelled = false;
    bool stopped_early = false;
};

bool scan_deleted(const Volume& volume, const ScanOptions& options,
                  std::vector<DeletedEntry>& entries, ScanStats& stats,
                  std::string& error, std::vector<std::string>& warnings);

// Reconstructs a path by walking parent references.  Never throws and always
// produces a printable path, using "?orphan-<n>" markers when metadata is gone.
std::wstring resolve_path(const Volume& volume, uint64_t record_index,
                          const FileName& name, uint32_t max_depth = 64);

}  // namespace diskreco::ntfs
