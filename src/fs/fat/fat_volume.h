// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Read-only FAT12/16/32 volume access: FAT lookups, cluster chains, directories
// and file ranges.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "fs/block_reader.h"
#include "fs/fat/fat_boot.h"
#include "fs/fat/fat_dir.h"

namespace diskreco::fat {

struct FileLocation {
    std::vector<uint32_t> clusters;
    bool contiguous_assumed = false;  // chain was free; reading forward by size
    bool truncated = false;           // chain ends before the recorded size
};

class Volume {
public:
    Volume() = default;

    static bool open(BlockReader& reader, Volume& out, std::string& error,
                     std::vector<std::string>& warnings);

    const BootSector& boot() const { return boot_; }
    uint64_t cluster_size() const { return boot_.cluster_size(); }
    uint32_t max_cluster() const { return boot_.max_cluster(); }
    bool valid_cluster(uint32_t cluster) const { return fat::valid_cluster(boot_, cluster); }

    bool read_fat_entry(uint32_t cluster, uint32_t& value, std::string& error) const;

    bool read_directory(uint32_t first_cluster, std::vector<uint8_t>& out,
                        std::string& error) const;
    bool read_root_directory(std::vector<uint8_t>& out, std::string& error) const;

    bool locate_file(const DirEntry& entry, FileLocation& location,
                     std::string& error) const;

    bool read_location(const DirEntry& entry, const FileLocation& location,
                       uint64_t offset, size_t length, std::vector<uint8_t>& out,
                       std::string& error) const;

    bool read_cluster(uint32_t cluster, std::vector<uint8_t>& out,
                      std::string& error) const;

private:
    bool read_fat_bytes(uint64_t offset, uint8_t* out, size_t length,
                        std::string& error) const;

    BlockReader* reader_ = nullptr;
    BootSector boot_;
    uint64_t fat_offset_ = 0;
    uint64_t root_offset_ = 0;

    mutable std::vector<uint8_t> fat_cache_;
    mutable uint64_t fat_cache_offset_ = UINT64_MAX;
};

// Returns true when the leading bytes of `data` match the signature implied by
// `file_name`'s extension.  Used only to rank recovery candidates, never to
// reject a file outright.
bool content_matches_extension(const std::wstring& file_name,
                               const uint8_t* data, size_t length);

}  // namespace diskreco::fat
