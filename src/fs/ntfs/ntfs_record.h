// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// NTFS file record ("FILE" record) parsing: update-sequence fixups, attribute
// iteration, $FILE_NAME and $DATA/$ATTRIBUTE_LIST extraction.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "fs/ntfs/ntfs_runlist.h"

namespace diskreco::ntfs {

constexpr uint32_t kFileRecordMagic = 0x454C4946;  // "FILE"
constexpr uint32_t kAttrStandardInformation = 0x10;
constexpr uint32_t kAttrAttributeList = 0x20;
constexpr uint32_t kAttrFileName = 0x30;
constexpr uint32_t kAttrData = 0x80;
constexpr uint32_t kAttrEnd = 0xFFFFFFFF;

constexpr uint16_t kRecordFlagInUse = 0x0001;
constexpr uint16_t kRecordFlagDirectory = 0x0002;

struct FileName {
    uint64_t parent_record = 0;
    uint16_t parent_sequence = 0;
    uint64_t allocated_size = 0;
    uint64_t real_size = 0;
    uint32_t flags = 0;
    uint8_t name_space = 0;
    std::wstring name;
};

struct DataStream {
    std::wstring name;  // empty for the unnamed $DATA stream
    bool resident = false;
    std::vector<uint8_t> resident_data;
    std::vector<Run> runs;
    uint64_t allocated_size = 0;
    uint64_t real_size = 0;
    uint64_t initialized_size = 0;
    uint16_t flags = 0;
    bool runs_complete = true;

    bool compressed() const { return (flags & 0x0001) != 0; }
    bool encrypted() const { return (flags & 0x4000) != 0; }
    bool sparse() const { return (flags & 0x8000) != 0; }
};

struct FileRecord {
    uint64_t index = 0;
    uint16_t sequence = 0;
    bool in_use = false;
    bool directory = false;
    bool is_extension = false;
    uint64_t base_record = 0;
    bool has_attribute_list = false;
    std::vector<uint32_t> attribute_types;
    std::vector<FileName> file_names;
    std::vector<DataStream> data_streams;

    bool has_unnamed_data() const;
    const DataStream* unnamed_data() const;
    const FileName* best_name() const;
};

// Applies the NTFS update sequence array (fixup) in place.  `record` must be
// writable and `length` its full size.
bool apply_update_sequence(uint8_t* record, size_t length, uint32_t sector_size,
                           std::string& error);

// Parses a raw record, applying fixups to an internal copy.  `index` is the
// record number in the MFT and is stored for reporting.
bool parse_file_record(const uint8_t* raw, size_t length, uint32_t sector_size,
                       uint64_t index, FileRecord& out, std::string& error);

// True if `raw` starts with the FILE magic (before fixups).
bool looks_like_file_record(const uint8_t* raw, size_t length);

// True if the whole buffer is zero. NTFS preallocates MFT slots as zeroed
// records; these are unallocated space, not corruption.
bool is_zeroed_slot(const uint8_t* raw, size_t length);

}  // namespace diskreco::ntfs
