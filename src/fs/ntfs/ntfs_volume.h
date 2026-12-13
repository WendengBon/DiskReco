// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Read-only NTFS volume view: boot sector, $MFT runlist, record access and
// stream reads.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fs/block_reader.h"
#include "fs/ntfs/ntfs_boot.h"
#include "fs/ntfs/ntfs_record.h"
#include "fs/ntfs/ntfs_runlist.h"

namespace diskreco::ntfs {

class Volume {
public:
    Volume() = default;

    static bool open(BlockReader& reader, Volume& out, std::string& error);

    const BootSector& boot() const { return boot_; }
    uint32_t record_size() const { return record_size_; }
    uint64_t record_count() const { return record_count_; }
    const std::vector<Run>& mft_runs() const { return mft_runs_; }
    const std::vector<std::string>& warnings() const { return warnings_; }

    // When is_empty_slot is non-null it is set to true if the on-disk record is
    // entirely zero (an unallocated/preallocated MFT slot), as opposed to a
    // record that starts with FILE magic but fails validation (real corruption).
    bool read_record(uint64_t index, FileRecord& out, std::string& error,
                     bool* is_empty_slot = nullptr) const;

    // Reads a byte range from a $DATA stream, zero-filling sparse runs.
    bool read_stream(const DataStream& stream, uint64_t offset, size_t length,
                     std::vector<uint8_t>& out, std::string& error) const;

private:
    BlockReader* reader_ = nullptr;
    BootSector boot_;
    uint32_t record_size_ = 0;
    std::vector<Run> mft_runs_;
    uint64_t mft_size_ = 0;
    uint64_t record_count_ = 0;
    std::vector<std::string> warnings_;
};

// Shared runlist reader used by the volume and by recovery.
bool read_runs(BlockReader& reader, const std::vector<Run>& runs,
               uint64_t cluster_size, uint64_t stream_size, uint64_t offset,
               size_t length, std::vector<uint8_t>& out, std::string& error);

}  // namespace diskreco::ntfs
