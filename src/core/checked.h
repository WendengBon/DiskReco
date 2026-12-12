// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Overflow-checked arithmetic for offsets derived from untrusted on-disk
// metadata.  A corrupt filesystem must never turn an offset calculation into a
// wrap-around read.

#pragma once

#include <cstdint>
#include <limits>

namespace diskreco::checked {

inline bool add(uint64_t a, uint64_t b, uint64_t& out) {
    if (a > std::numeric_limits<uint64_t>::max() - b) {
        return false;
    }
    out = a + b;
    return true;
}

inline bool mul(uint64_t a, uint64_t b, uint64_t& out) {
    if (a != 0 && b > std::numeric_limits<uint64_t>::max() / a) {
        return false;
    }
    out = a * b;
    return true;
}

inline bool align_up(uint64_t value, uint64_t alignment, uint64_t& out) {
    if (alignment == 0) {
        return false;
    }
    const uint64_t mask = alignment - 1;
    if (value > std::numeric_limits<uint64_t>::max() - mask) {
        return false;
    }
    out = (value + mask) & ~mask;
    return true;
}

}  // namespace diskreco::checked
