// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "core/bytes.h"
#include "core/checked.h"

using namespace diskreco;

TEST(bytes_little_endian) {
    const uint8_t data[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    CHECK_EQ(bytes::le16(data), 0x0201);
    CHECK_EQ(bytes::le32(data), 0x04030201u);
    CHECK_EQ(bytes::le64(data), 0x0807060504030201ull);
    CHECK_EQ(bytes::le_n(data, 3), 0x030201ull);
    CHECK_EQ(bytes::le_n(data, 8), 0x0807060504030201ull);
    CHECK_EQ(bytes::be16(data), 0x0102);
    CHECK_EQ(bytes::be32(data), 0x01020304u);
}

TEST(bytes_sign_extend) {
    CHECK_EQ(bytes::sign_extend(0x7F, 8), 127);
    CHECK_EQ(bytes::sign_extend(0x80, 8), -128);
    CHECK_EQ(bytes::sign_extend(0xFFFF, 16), -1);
    CHECK_EQ(bytes::sign_extend(0x8000, 16), -32768);
    CHECK_EQ(bytes::sign_extend(0x07FFFFFF, 28), 0x07FFFFFF);
    CHECK_EQ(bytes::sign_extend(0x0FFFFFFF, 28), -1);
}

TEST(bytes_alignment) {
    CHECK(bytes::is_power_of_two(512));
    CHECK(!bytes::is_power_of_two(0));
    CHECK(!bytes::is_power_of_two(300));
    CHECK_EQ(bytes::align_down(1000, 512), 512);
    uint64_t aligned = 0;
    CHECK(bytes::align_up(1000, 512, aligned));
    CHECK_EQ(aligned, 1024);
}

TEST(checked_arithmetic) {
    uint64_t out = 0;
    CHECK(checked::add(1, 2, out));
    CHECK_EQ(out, 3);
    CHECK(!checked::add(UINT64_MAX, 1, out));

    CHECK(checked::mul(4096, 1024, out));
    CHECK_EQ(out, 4194304);
    CHECK(!checked::mul(UINT64_MAX, 2, out));

    CHECK(checked::align_up(1000, 512, out));
    CHECK_EQ(out, 1024);
    CHECK(!checked::align_up(UINT64_MAX, 512, out));
}
