// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "fs/ntfs/ntfs_boot.h"

#include <cstring>

using namespace diskreco;

namespace {

std::vector<uint8_t> make_boot(uint16_t sector_size, uint8_t spc,
                               uint64_t total_sectors, uint64_t mft_lcn,
                               int8_t record_size) {
    std::vector<uint8_t> boot(512, 0);
    boot[0] = 0xEB;
    boot[1] = 0x52;
    boot[2] = 0x90;
    std::memcpy(boot.data() + 3, "NTFS    ", 8);
    bytes::put_le16(boot.data() + 0x0B, sector_size);
    boot[0x0D] = spc;
    bytes::put_le64(boot.data() + 0x28, total_sectors);
    bytes::put_le64(boot.data() + 0x30, mft_lcn);
    bytes::put_le64(boot.data() + 0x38, mft_lcn + 1);
    boot[0x40] = static_cast<uint8_t>(record_size);
    boot[0x44] = static_cast<uint8_t>(-10);
    bytes::put_le64(boot.data() + 0x48, 0x1122334455667788ull);
    boot[0x50] = 3;
    boot[0x51] = 1;
    boot[510] = 0x55;
    boot[511] = 0xAA;
    return boot;
}

}  // namespace

TEST(ntfs_boot_sector_parses) {
    const std::vector<uint8_t> boot = make_boot(512, 8, 65536, 4, -10);
    ntfs::BootSector parsed;
    std::string error;
    CHECK(ntfs::parse_boot_sector(boot.data(), boot.size(), parsed, error));
    CHECK_EQ(parsed.bytes_per_sector, 512);
    CHECK_EQ(parsed.sectors_per_cluster, 8);
    CHECK_EQ(parsed.cluster_size(), 4096u);
    CHECK_EQ(parsed.file_record_size(), 1024u);
    CHECK_EQ(parsed.cluster_count(), 8192u);
    CHECK_EQ(parsed.mft_byte_offset(), 16384u);
    CHECK_EQ(parsed.volume_serial, 0x1122334455667788ull);
    CHECK_EQ(parsed.major_version, 3);
    CHECK_EQ(parsed.minor_version, 1);
}

TEST(ntfs_boot_sector_rejects_bad_sector_size) {
    std::vector<uint8_t> boot = make_boot(513, 8, 65536, 4, -10);
    ntfs::BootSector parsed;
    std::string error;
    CHECK(!ntfs::parse_boot_sector(boot.data(), boot.size(), parsed, error));

    boot = make_boot(512, 3, 65536, 4, -10);
    CHECK(!ntfs::parse_boot_sector(boot.data(), boot.size(), parsed, error));

    boot = make_boot(512, 8, 65536, 999999, -10);
    CHECK(!ntfs::parse_boot_sector(boot.data(), boot.size(), parsed, error));
}

TEST(ntfs_looks_like) {
    const std::vector<uint8_t> boot = make_boot(512, 8, 65536, 4, -10);
    CHECK(ntfs::looks_like_ntfs(boot.data(), boot.size()));
    std::vector<uint8_t> broken = boot;
    broken[3] = 'X';
    CHECK(!ntfs::looks_like_ntfs(broken.data(), broken.size()));
}
