// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "fs/ntfs/ntfs_record.h"
#include "platform/utf.h"

#include <cstring>
#include <vector>

using namespace diskreco;

namespace {

size_t align8(size_t value) {
    return (value + 7) & ~static_cast<size_t>(7);
}

void write_attribute_header(std::vector<uint8_t>& record, size_t offset,
                            uint32_t type, uint32_t length, bool non_resident,
                            uint16_t attribute_id) {
    bytes::put_le32(record.data() + offset, type);
    bytes::put_le32(record.data() + offset + 4, length);
    record[offset + 8] = non_resident ? 1 : 0;
    record[offset + 9] = 0;
    bytes::put_le16(record.data() + offset + 10, 0);
    bytes::put_le16(record.data() + offset + 12, 0);
    bytes::put_le16(record.data() + offset + 14, attribute_id);
}

std::vector<uint8_t> make_record(const std::wstring& name,
                                 const std::string& data, bool in_use,
                                 bool directory, uint64_t parent = 5,
                                 uint64_t base_record = 0) {
    std::vector<uint8_t> record(1024, 0);
    bytes::put_le32(record.data(), 0x454C4946);  // FILE
    bytes::put_le16(record.data() + 0x04, 0x30);  // USA offset
    bytes::put_le16(record.data() + 0x06, 3);     // 2 sectors + 1
    bytes::put_le16(record.data() + 0x10, 7);     // sequence
    bytes::put_le16(record.data() + 0x12, 1);     // link count
    bytes::put_le16(record.data() + 0x14, 0x38);  // attributes offset
    uint16_t flags = 0;
    if (in_use) {
        flags |= 0x0001;
    }
    if (directory) {
        flags |= 0x0002;
    }
    bytes::put_le16(record.data() + 0x16, flags);
    bytes::put_le64(record.data() + 0x20, base_record);
    bytes::put_le32(record.data() + 0x2C, 42);  // record number (informational)

    const std::string utf16_name = utf::wstring_to_utf16le(name);
    const uint32_t file_name_value_length =
        static_cast<uint32_t>(66 + utf16_name.size());
    const uint32_t file_name_attribute_length =
        static_cast<uint32_t>(align8(24 + file_name_value_length));

    size_t position = 0x38;
    write_attribute_header(record, position, 0x30, file_name_attribute_length,
                           false, 1);
    bytes::put_le32(record.data() + position + 0x10, file_name_value_length);
    bytes::put_le16(record.data() + position + 0x14, 24);
    uint8_t* file_name = record.data() + position + 24;
    bytes::put_le64(file_name, parent | (uint64_t{5} << 48));
    bytes::put_le64(file_name + 40, data.size());
    bytes::put_le64(file_name + 48, data.size());
    bytes::put_le32(file_name + 56, 0);
    file_name[64] = static_cast<uint8_t>(name.size());
    file_name[65] = 1;  // Win32 namespace
    std::memcpy(file_name + 66, utf16_name.data(), utf16_name.size());

    position += file_name_attribute_length;
    const uint32_t data_value_length = static_cast<uint32_t>(data.size());
    const uint32_t data_attribute_length =
        static_cast<uint32_t>(align8(24 + data_value_length));
    write_attribute_header(record, position, 0x80, data_attribute_length, false, 2);
    bytes::put_le32(record.data() + position + 0x10, data_value_length);
    bytes::put_le16(record.data() + position + 0x14, 24);
    if (!data.empty()) {
        std::memcpy(record.data() + position + 24, data.data(), data.size());
    }

    position += data_attribute_length;
    bytes::put_le32(record.data() + position, 0xFFFFFFFF);
    const size_t used = position + 4;
    bytes::put_le32(record.data() + 0x18, static_cast<uint32_t>(used));
    bytes::put_le32(record.data() + 0x1C, static_cast<uint32_t>(record.size()));

    // Build the update sequence array last: it depends on the final bytes.
    bytes::put_le16(record.data() + 0x30, 0x0001);
    for (size_t sector = 0; sector < record.size() / 512; ++sector) {
        uint8_t* trailer = record.data() + (sector + 1) * 512 - 2;
        bytes::put_le16(record.data() + 0x30 + 2 * (sector + 1),
                        bytes::le16(trailer));
        bytes::put_le16(trailer, 0x0001);
    }
    return record;
}

}  // namespace

TEST(ntfs_record_parses_filename_and_resident_data) {
    const std::vector<uint8_t> raw = make_record(L"notes.txt", "hello", false, false);
    ntfs::FileRecord record;
    std::string error;
    CHECK(ntfs::parse_file_record(raw.data(), raw.size(), 512, 42, record, error));
    CHECK_EQ(record.sequence, 7);
    CHECK(!record.in_use);
    CHECK(!record.directory);
    CHECK(!record.is_extension);
    CHECK_EQ(record.file_names.size(), 1u);
    CHECK_EQ(record.file_names[0].name, std::wstring(L"notes.txt"));
    CHECK_EQ(record.file_names[0].parent_record, 5u);
    CHECK_EQ(record.file_names[0].parent_sequence, 5);
    CHECK(record.has_unnamed_data());
    const ntfs::DataStream* stream = record.unnamed_data();
    CHECK(stream != nullptr);
    CHECK(stream->resident);
    CHECK_EQ(stream->real_size, 5u);
    CHECK_EQ(std::string(stream->resident_data.begin(), stream->resident_data.end()),
             std::string("hello"));
}

TEST(ntfs_record_in_use_and_directory_flags) {
    const std::vector<uint8_t> raw = make_record(L"folder", "", true, true);
    ntfs::FileRecord record;
    std::string error;
    CHECK(ntfs::parse_file_record(raw.data(), raw.size(), 512, 0, record, error));
    CHECK(record.in_use);
    CHECK(record.directory);
}

TEST(ntfs_record_detects_extension_record) {
    const std::vector<uint8_t> raw =
        make_record(L"ext", "x", false, false, 5, 1234);
    ntfs::FileRecord record;
    std::string error;
    CHECK(ntfs::parse_file_record(raw.data(), raw.size(), 512, 0, record, error));
    CHECK(record.is_extension);
    CHECK_EQ(record.base_record, 1234u);
}

TEST(ntfs_record_rejects_torn_fixup) {
    std::vector<uint8_t> raw = make_record(L"torn", "x", false, false);
    raw[510] ^= 0xFF;  // corrupt the first sector trailer
    ntfs::FileRecord record;
    std::string error;
    CHECK(!ntfs::parse_file_record(raw.data(), raw.size(), 512, 0, record, error));
}

TEST(ntfs_record_rejects_wrong_magic) {
    std::vector<uint8_t> raw = make_record(L"x", "y", false, false);
    raw[0] = 'X';
    ntfs::FileRecord record;
    std::string error;
    CHECK(!ntfs::parse_file_record(raw.data(), raw.size(), 512, 0, record, error));
}

TEST(ntfs_zeroed_slot_is_empty_not_corrupt) {
    const std::vector<uint8_t> zeroed(1024, 0);
    CHECK(ntfs::is_zeroed_slot(zeroed.data(), zeroed.size()));
    CHECK(!ntfs::looks_like_file_record(zeroed.data(), zeroed.size()));

    std::vector<uint8_t> real = make_record(L"x", "y", false, false);
    CHECK(!ntfs::is_zeroed_slot(real.data(), real.size()));
    CHECK(ntfs::looks_like_file_record(real.data(), real.size()));

    // A single non-zero byte anywhere means it is not a clean empty slot.
    real.assign(1024, 0);
    real[700] = 0x01;
    CHECK(!ntfs::is_zeroed_slot(real.data(), real.size()));
    CHECK(ntfs::is_zeroed_slot(nullptr, 1024) == false);
}
