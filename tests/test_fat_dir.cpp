// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "fs/fat/fat_dir.h"

#include <cstring>
#include <vector>

using namespace diskreco;

namespace {

void set_short_entry(uint8_t* entry, const char* name11, uint8_t attributes,
                     uint16_t first_cluster, uint32_t size, bool deleted) {
    std::memcpy(entry, name11, 11);
    if (deleted) {
        entry[0] = 0xE5;
    }
    entry[11] = attributes;
    entry[12] = 0;
    entry[13] = 0;
    bytes::put_le16(entry + 26, first_cluster);
    bytes::put_le32(entry + 28, size);
}

void set_lfn_entry(uint8_t* entry, uint8_t sequence, const wchar_t* text,
                   uint8_t checksum) {
    std::memset(entry, 0xFF, 32);
    entry[0] = sequence;
    entry[11] = 0x0F;
    entry[13] = checksum;
    const size_t positions[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    for (size_t i = 0; i < 13; ++i) {
        const wchar_t unit = text[i];
        if (unit == 0) {
            bytes::put_le16(entry + positions[i], 0x0000);
            continue;
        }
        bytes::put_le16(entry + positions[i], static_cast<uint16_t>(unit));
    }
}

}  // namespace

TEST(fat_directory_reads_short_names) {
    uint8_t dir[64] = {};
    const char short_name[11] = {'R', 'E', 'P', 'O', 'R', 'T', ' ', ' ', 'T', 'X', 'T'};
    set_short_entry(dir, short_name, 0x20, 3, 1234, false);
    dir[32] = 0x00;  // end marker

    std::vector<fat::DirEntry> entries;
    std::string error;
    CHECK(fat::parse_directory(dir, sizeof(dir), entries, error));
    CHECK_EQ(entries.size(), 1u);
    CHECK_EQ(entries[0].name, std::wstring(L"REPORT.TXT"));
    CHECK_EQ(entries[0].first_cluster, 3u);
    CHECK_EQ(entries[0].size, 1234u);
    CHECK(!entries[0].deleted);
}

TEST(fat_directory_assembles_long_name) {
    uint8_t dir[96] = {};
    const char short_name[11] = {'L', 'O', 'N', 'G', 'N', 'A', '~', '1', 'T', 'X', 'T'};
    const uint8_t checksum = fat::short_name_checksum(
        reinterpret_cast<const uint8_t*>(short_name));
    set_lfn_entry(dir, 0x41, L"Long Name.txt", checksum);
    set_short_entry(dir + 32, short_name, 0x20, 7, 99, false);
    dir[64] = 0x00;

    std::vector<fat::DirEntry> entries;
    std::string error;
    CHECK(fat::parse_directory(dir, sizeof(dir), entries, error));
    CHECK_EQ(entries.size(), 1u);
    CHECK_EQ(entries[0].name, std::wstring(L"Long Name.txt"));
    CHECK(entries[0].lfn_recovered);
    CHECK_EQ(entries[0].first_cluster, 7u);
}

TEST(fat_directory_rejects_lfn_checksum_mismatch) {
    uint8_t dir[96] = {};
    const char short_name[11] = {'L', 'O', 'N', 'G', 'N', 'A', '~', '1', 'T', 'X', 'T'};
    set_lfn_entry(dir, 0x41, L"Long Name.txt", 0x00);  // wrong checksum
    set_short_entry(dir + 32, short_name, 0x20, 7, 99, false);
    dir[64] = 0x00;

    std::vector<fat::DirEntry> entries;
    std::string error;
    CHECK(fat::parse_directory(dir, sizeof(dir), entries, error));
    CHECK_EQ(entries.size(), 1u);
    CHECK_EQ(entries[0].name, std::wstring(L"LONGNA~1.TXT"));
    CHECK(!entries[0].lfn_recovered);
}

TEST(fat_directory_marks_deleted_short_name) {
    uint8_t dir[64] = {};
    const char short_name[11] = {'R', 'E', 'P', 'O', 'R', 'T', ' ', ' ', 'T', 'X', 'T'};
    set_short_entry(dir, short_name, 0x20, 5, 42, true);
    dir[32] = 0x00;

    std::vector<fat::DirEntry> entries;
    std::string error;
    CHECK(fat::parse_directory(dir, sizeof(dir), entries, error));
    CHECK_EQ(entries.size(), 1u);
    CHECK(entries[0].deleted);
    CHECK_EQ(entries[0].name, std::wstring(L"_EPORT.TXT"));
    CHECK_EQ(entries[0].raw_first_cluster, 5u);
}

TEST(fat_directory_skips_volume_label) {
    uint8_t dir[64] = {};
    const char label[11] = {'M', 'Y', 'D', 'I', 'S', 'K', ' ', ' ', ' ', ' ', ' '};
    set_short_entry(dir, label, 0x08, 0, 0, false);
    dir[32] = 0x00;

    std::vector<fat::DirEntry> entries;
    std::string error;
    CHECK(fat::parse_directory(dir, sizeof(dir), entries, error));
    CHECK(entries.empty());
}
