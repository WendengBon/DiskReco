// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "fs/mbr.h"

#include <cstring>
#include <vector>

using namespace diskreco;

namespace {

void set_entry(uint8_t* sector, int index, uint8_t type, uint32_t start,
               uint32_t count, bool bootable = false) {
    uint8_t* entry = sector + 446 + index * 16;
    entry[0] = bootable ? 0x80 : 0x00;
    entry[4] = type;
    bytes::put_le32(entry + 8, start);
    bytes::put_le32(entry + 12, count);
}

void set_signature(uint8_t* sector) {
    sector[510] = 0x55;
    sector[511] = 0xAA;
}

}  // namespace

TEST(mbr_primary_partitions) {
    uint8_t sector[512] = {};
    set_entry(sector, 0, 0x07, 2048, 4096);
    set_entry(sector, 1, 0x0C, 6144, 8192, true);
    set_signature(sector);
    bytes::put_le32(sector + 440, 0x12345678);

    MbrInfo info;
    std::string error;
    CHECK(parse_mbr_sector(sector, sizeof(sector), info, error));
    CHECK(info.signature_ok);
    CHECK_EQ(info.disk_signature, 0x12345678u);
    CHECK_EQ(info.partitions.size(), 2u);
    CHECK_EQ(info.partitions[0].type, 0x07);
    CHECK_EQ(info.partitions[0].start_lba, 2048u);
    CHECK_EQ(info.partitions[1].start_lba, 6144u);
    CHECK(info.partitions[1].bootable);
}

TEST(mbr_rejects_missing_signature) {
    uint8_t sector[512] = {};
    MbrInfo info;
    std::string error;
    CHECK(!parse_mbr_sector(sector, sizeof(sector), info, error));
    CHECK(!error.empty());
}

TEST(mbr_extended_chain) {
    const size_t sectors = 4096;
    std::vector<uint8_t> disk(sectors * 512, 0);

    uint8_t* mbr = disk.data();
    set_entry(mbr, 0, 0x0F, 100, 3000);
    set_signature(mbr);

    uint8_t* ebr1 = disk.data() + 100 * 512;
    set_entry(ebr1, 0, 0x06, 1, 500);
    set_entry(ebr1, 1, 0x0F, 1000, 1500);
    set_signature(ebr1);

    uint8_t* ebr2 = disk.data() + 1100 * 512;
    set_entry(ebr2, 0, 0x06, 1, 400);
    set_signature(ebr2);

    MemoryReader reader(disk);
    MbrInfo info;
    std::string error;
    CHECK(read_mbr(reader, info, error));
    CHECK_EQ(info.partitions.size(), 3u);
    CHECK_EQ(info.partitions[0].start_lba, 100u);
    CHECK_EQ(info.partitions[1].start_lba, 101u);
    CHECK(info.partitions[1].logical);
    CHECK_EQ(info.partitions[2].start_lba, 1101u);
    CHECK(info.partitions[2].logical);
}

TEST(mbr_detects_protective_gpt) {
    uint8_t sector[512] = {};
    set_entry(sector, 0, 0xEE, 1, 0xFFFFFFFF);
    set_signature(sector);

    MbrInfo info;
    std::string error;
    CHECK(parse_mbr_sector(sector, sizeof(sector), info, error));
    CHECK(info.protective_gpt);
    CHECK_EQ(info.partitions.size(), 1u);
    CHECK(!info.warnings.empty());
}
