// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/ntfs/ntfs_record.h"

#include "core/bytes.h"
#include "platform/utf.h"

#include <algorithm>
#include <cstring>

namespace diskreco::ntfs {
namespace {

constexpr size_t kRecordHeaderSize = 48;
constexpr size_t kAttrHeaderSize = 16;
constexpr size_t kResidentHeaderSize = 24;
constexpr size_t kNonResidentHeaderSize = 64;
constexpr size_t kFileNameFixedSize = 66;

bool parse_attribute_name(const uint8_t* attribute, size_t attribute_length,
                          std::wstring& name, std::string& error) {
    const uint8_t name_length = attribute[0x09];
    const uint16_t name_offset = bytes::le16(attribute + 0x0A);
    if (name_length == 0) {
        name.clear();
        return true;
    }
    const size_t bytes = static_cast<size_t>(name_length) * 2;
    if (name_offset < kAttrHeaderSize ||
        name_offset + bytes > attribute_length) {
        error = "attribute name lies outside the attribute";
        return false;
    }
    name = utf::utf16le_to_wstring(attribute + name_offset, bytes);
    return true;
}

bool parse_file_name_attribute(const uint8_t* value, size_t value_length,
                               FileName& out, std::string& error) {
    if (value_length < kFileNameFixedSize) {
        error = "$FILE_NAME attribute is too short";
        return false;
    }
    const uint64_t parent = bytes::le64(value);
    out.parent_record = parent & 0x0000FFFFFFFFFFFFull;
    out.parent_sequence = static_cast<uint16_t>(parent >> 48);
    out.allocated_size = bytes::le64(value + 40);
    out.real_size = bytes::le64(value + 48);
    out.flags = bytes::le32(value + 56);
    const uint8_t name_length = value[64];
    out.name_space = value[65];
    const size_t name_bytes = static_cast<size_t>(name_length) * 2;
    if (name_length == 0 || kFileNameFixedSize + name_bytes > value_length) {
        error = "$FILE_NAME has an invalid name length";
        return false;
    }
    out.name = utf::utf16le_to_wstring(value + kFileNameFixedSize, name_bytes);
    return true;
}

bool parse_data_attribute(const uint8_t* attribute, size_t attribute_length,
                          bool non_resident, DataStream& out, std::string& error) {
    out = DataStream{};
    if (!parse_attribute_name(attribute, attribute_length, out.name, error)) {
        return false;
    }

    if (!non_resident) {
        out.resident = true;
        const uint32_t value_length = bytes::le32(attribute + 0x10);
        const uint16_t value_offset = bytes::le16(attribute + 0x14);
        if (value_offset < kResidentHeaderSize ||
            static_cast<uint64_t>(value_offset) + value_length > attribute_length) {
            error = "resident $DATA value lies outside the attribute";
            return false;
        }
        out.resident_data.assign(attribute + value_offset,
                                 attribute + value_offset + value_length);
        out.real_size = value_length;
        out.allocated_size = value_length;
        out.initialized_size = value_length;
        return true;
    }

    if (attribute_length < kNonResidentHeaderSize) {
        error = "non-resident $DATA attribute is too short";
        return false;
    }
    const uint64_t start_vcn = bytes::le64(attribute + 0x10);
    const uint64_t last_vcn = bytes::le64(attribute + 0x18);
    const uint16_t run_offset = bytes::le16(attribute + 0x20);
    const uint16_t flags = bytes::le16(attribute + 0x0C);
    out.flags = flags;
    out.allocated_size = bytes::le64(attribute + 0x28);
    out.real_size = bytes::le64(attribute + 0x30);
    out.initialized_size = bytes::le64(attribute + 0x38);

    if (run_offset < kNonResidentHeaderSize || run_offset >= attribute_length) {
        error = "non-resident $DATA has an invalid runlist offset";
        return false;
    }
    if (!decode_runlist(attribute + run_offset, attribute_length - run_offset,
                        start_vcn, out.runs, error)) {
        return false;
    }

    const uint64_t covered = start_vcn + total_clusters(out.runs);
    out.runs_complete = covered > last_vcn;
    if (!out.runs_complete && (flags & 0x0001) == 0) {
        // A truncated runlist is still usable for the clusters that are mapped;
        // the scan marks the file as partially recoverable.
    }
    return true;
}

}  // namespace

bool looks_like_file_record(const uint8_t* raw, size_t length) {
    return raw != nullptr && length >= kRecordHeaderSize &&
           bytes::le32(raw) == kFileRecordMagic;
}

bool is_zeroed_slot(const uint8_t* raw, size_t length) {
    if (raw == nullptr) {
        return false;
    }
    for (size_t i = 0; i < length; ++i) {
        if (raw[i] != 0) {
            return false;
        }
    }
    return true;
}

bool apply_update_sequence(uint8_t* record, size_t length, uint32_t sector_size,
                           std::string& error) {
    if (record == nullptr || length < kRecordHeaderSize) {
        error = "file record is too short";
        return false;
    }
    if (bytes::le32(record) != kFileRecordMagic) {
        error = "missing FILE record magic";
        return false;
    }
    if (sector_size < 128 || !bytes::is_power_of_two(sector_size) ||
        length % sector_size != 0) {
        error = "record size is not a multiple of the sector size";
        return false;
    }

    const uint16_t usa_offset = bytes::le16(record + 0x04);
    const uint16_t usa_count = bytes::le16(record + 0x06);
    const size_t expected_count = length / sector_size + 1;
    if (usa_offset < kRecordHeaderSize || usa_count != expected_count ||
        static_cast<size_t>(usa_offset) + usa_count * 2 > length) {
        error = "invalid update sequence array";
        return false;
    }

    const uint8_t* usa = record + usa_offset;
    const uint16_t sequence_number = bytes::le16(usa);
    for (size_t sector = 0; sector < length / sector_size; ++sector) {
        uint8_t* trailer = record + (sector + 1) * sector_size - 2;
        const uint16_t stored = bytes::le16(trailer);
        if (stored != sequence_number) {
            error = "update sequence mismatch (torn or corrupt record)";
            return false;
        }
        bytes::put_le16(trailer, bytes::le16(usa + 2 * (sector + 1)));
    }
    return true;
}

bool FileRecord::has_unnamed_data() const {
    for (const DataStream& stream : data_streams) {
        if (stream.name.empty()) {
            return true;
        }
    }
    return false;
}

const DataStream* FileRecord::unnamed_data() const {
    for (const DataStream& stream : data_streams) {
        if (stream.name.empty()) {
            return &stream;
        }
    }
    return nullptr;
}

const FileName* FileRecord::best_name() const {
    const FileName* best = nullptr;
    int best_rank = -1;
    for (const FileName& name : file_names) {
        int rank = 0;
        switch (name.name_space) {
            case 3: rank = 4; break;  // Win32 & DOS
            case 1: rank = 3; break;  // Win32
            case 0: rank = 2; break;  // POSIX
            case 2: rank = 1; break;  // DOS
            default: rank = 0; break;
        }
        if (rank > best_rank ||
            (rank == best_rank && best != nullptr && name.name.size() > best->name.size())) {
            best = &name;
            best_rank = rank;
        }
    }
    return best;
}

bool parse_file_record(const uint8_t* raw, size_t length, uint32_t sector_size,
                       uint64_t index, FileRecord& out, std::string& error) {
    if (!looks_like_file_record(raw, length)) {
        error = "not a FILE record";
        return false;
    }

    std::vector<uint8_t> record(raw, raw + length);
    if (!apply_update_sequence(record.data(), record.size(), sector_size, error)) {
        return false;
    }

    FileRecord parsed;
    parsed.index = index;
    parsed.sequence = bytes::le16(record.data() + 0x10);
    const uint16_t flags = bytes::le16(record.data() + 0x16);
    parsed.in_use = (flags & kRecordFlagInUse) != 0;
    parsed.directory = (flags & kRecordFlagDirectory) != 0;
    parsed.base_record = bytes::le64(record.data() + 0x20) & 0x0000FFFFFFFFFFFFull;
    parsed.is_extension = parsed.base_record != 0;

    const uint16_t attribute_offset = bytes::le16(record.data() + 0x14);
    const uint32_t used = bytes::le32(record.data() + 0x18);
    const size_t limit = std::min<size_t>(record.size(), used);
    if (attribute_offset < kRecordHeaderSize || attribute_offset >= limit) {
        error = "invalid attribute offset in FILE record";
        return false;
    }

    size_t position = attribute_offset;
    bool saw_end = false;
    while (position + 4 <= limit) {
        const uint32_t type = bytes::le32(record.data() + position);
        if (type == kAttrEnd) {
            saw_end = true;
            break;
        }
        if (position + kAttrHeaderSize > limit) {
            error = "truncated attribute header";
            return false;
        }
        const uint32_t attribute_length = bytes::le32(record.data() + position + 0x04);
        if (attribute_length < kAttrHeaderSize ||
            attribute_length > limit - position) {
            error = "attribute runs past the record";
            return false;
        }
        const bool non_resident = record[position + 0x08] != 0;
        parsed.attribute_types.push_back(type);

        if (type == kAttrAttributeList) {
            parsed.has_attribute_list = true;
        } else if (type == kAttrFileName) {
            if (non_resident) {
                error = "$FILE_NAME cannot be non-resident";
                return false;
            }
            const uint32_t value_length = bytes::le32(record.data() + position + 0x10);
            const uint16_t value_offset = bytes::le16(record.data() + position + 0x14);
            if (value_offset < kResidentHeaderSize ||
                static_cast<uint64_t>(value_offset) + value_length > attribute_length) {
                error = "$FILE_NAME value lies outside the attribute";
                return false;
            }
            FileName name;
            if (!parse_file_name_attribute(record.data() + position + value_offset,
                                           value_length, name, error)) {
                return false;
            }
            parsed.file_names.push_back(std::move(name));
        } else if (type == kAttrData) {
            DataStream stream;
            if (!parse_data_attribute(record.data() + position, attribute_length,
                                      non_resident, stream, error)) {
                return false;
            }
            parsed.data_streams.push_back(std::move(stream));
        }

        if (attribute_length % 8 != 0) {
            error = "attribute length is not 8-byte aligned";
            return false;
        }
        position += attribute_length;
    }

    if (!saw_end) {
        error = "FILE record has no attribute terminator";
        return false;
    }

    out = std::move(parsed);
    return true;
}

}  // namespace diskreco::ntfs
