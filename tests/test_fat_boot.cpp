// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "fs/fat/fat_boot.h"

#include <cstring>
#include <vector>

using namespace diskreco;

namespace {

std::vector<uint8_t> make_fat16_boot() {
    std::vector<uint8_t> boot(512, 0);
    boot[0] = 0xEB;
    boot[1] = 0x3C;
    boot[2] = 0x90;
    std::memcpy(boot.data() + 3, "MSDOS5.0", 8);
    bytes::put_le16(boot.data() + 0x0B, 512);
    boot[0x0D] = 1;
    bytes::put_le16(boot.data() + 0x0E, 1);
    boot[0x10] = 2;
    bytes::put_le16(boot.data() + 0x11, 512);
    bytes::put_le16(boot.data() + 0x13, 8192);
    boot[0x15] = 0xF8;
    bytes::put_le16(boot.data() + 0x16, 32);
    boot[510] = 0x55;
    boot[511] = 0xAA;
    return boot;
}

std::vector<uint8_t> make_fat32_boot() {
    std::vector<uint8_t> boot(512, 0);
    boot[0] = 0xEB;
    boot[1] = 0x58;
    boot[2] = 0x90;
    std::memcpy(boot.data() + 3, "MSDOS5.0", 8);
    bytes::put_le16(boot.data() + 0x0B, 512);
    boot[0x0D] = 1;
    bytes::put_le16(boot.data() + 0x0E, 32);
    boot[0x10] = 2;
    bytes::put_le16(boot.data() + 0x11, 0);
    bytes::put_le16(boot.data() + 0x13, 0);
    boot[0x15] = 0xF8;
    bytes::put_le16(boot.data() + 0x16, 0);
    bytes::put_le32(boot.data() + 0x20, 100000);
    bytes::put_le32(boot.data() + 0x24, 200);
    bytes::put_le32(boot.data() + 0x2C, 2);
    bytes::put_le16(boot.data() + 0x30, 1);
    boot[510] = 0x55;
    boot[511] = 0xAA;
    return boot;
}

}  // namespace

TEST(fat16_boot_sector) {
    const std::vector<uint8_t> boot = make_fat16_boot();
    fat::BootSector parsed;
    std::string error;
    CHECK(fat::parse_boot_sector(boot.data(), boot.size(), parsed, error));
    CHECK(parsed.type == fat::FatType::Fat16);
    CHECK_EQ(parsed.cluster_size(), 512u);
    CHECK_EQ(parsed.first_data_sector(), 97u);
    CHECK_EQ(parsed.cluster_count(), 8095u);
    CHECK_EQ(parsed.max_cluster(), 8096u);
    CHECK(fat::valid_cluster(parsed, 2));
    CHECK(fat::valid_cluster(parsed, 8096));
    CHECK(!fat::valid_cluster(parsed, 8097));
}

TEST(fat32_boot_sector) {
    const std::vector<uint8_t> boot = make_fat32_boot();
    fat::BootSector parsed;
    std::string error;
    CHECK(fat::parse_boot_sector(boot.data(), boot.size(), parsed, error));
    CHECK(parsed.type == fat::FatType::Fat32);
    CHECK(parsed.fat32());
    CHECK_EQ(parsed.root_cluster, 2u);
    CHECK_EQ(parsed.cluster_count(), 99568u);
    CHECK_EQ(parsed.first_data_sector(), 432u);
}

TEST(fat_rejects_inconsistent_fat32) {
    std::vector<uint8_t> boot = make_fat32_boot();
    bytes::put_le32(boot.data() + 0x2C, 1);  // root cluster must be >= 2
    fat::BootSector parsed;
    std::string error;
    CHECK(!fat::parse_boot_sector(boot.data(), boot.size(), parsed, error));
}

TEST(fat_rejects_bad_sector_size) {
    std::vector<uint8_t> boot = make_fat16_boot();
    bytes::put_le16(boot.data() + 0x0B, 500);
    fat::BootSector parsed;
    std::string error;
    CHECK(!fat::parse_boot_sector(boot.data(), boot.size(), parsed, error));
}

TEST(fat_cluster_offset) {
    fat::BootSector parsed;
    std::string error;
    const std::vector<uint8_t> boot = make_fat16_boot();
    CHECK(fat::parse_boot_sector(boot.data(), boot.size(), parsed, error));
    uint64_t offset = 0;
    CHECK(fat::cluster_offset(parsed, 2, offset));
    CHECK_EQ(offset, 97u * 512u);
}
