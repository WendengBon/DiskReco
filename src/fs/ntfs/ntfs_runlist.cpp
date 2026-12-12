// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/ntfs/ntfs_runlist.h"

#include "core/bytes.h"
#include "core/checked.h"

namespace diskreco::ntfs {
namespace {

constexpr size_t kMaxRuns = 65536;

}  // namespace

bool decode_runlist(const uint8_t* data, size_t length, uint64_t start_vcn,
                    std::vector<Run>& runs, std::string& error) {
    runs.clear();
    if (data == nullptr && length != 0) {
        error = "null runlist pointer";
        return false;
    }

    size_t position = 0;
    uint64_t vcn = start_vcn;
    int64_t lcn = 0;
    bool terminated = false;

    while (position < length) {
        const uint8_t header = data[position++];
        if (header == 0) {
            terminated = true;
            break;
        }

        const unsigned length_size = header & 0x0F;
        const unsigned offset_size = header >> 4;
        if (length_size == 0 || length_size > 8 || offset_size > 8) {
            error = "invalid runlist field width";
            return false;
        }
        if (position + length_size + offset_size > length) {
            error = "runlist entry runs past the attribute";
            return false;
        }

        const uint64_t clusters = bytes::le_n(data + position, length_size);
        position += length_size;
        if (clusters == 0) {
            error = "zero-length data run";
            return false;
        }

        Run run;
        run.vcn = vcn;
        run.clusters = clusters;

        if (offset_size == 0) {
            run.sparse = true;
            run.lcn = 0;
        } else {
            const int64_t delta = bytes::sign_extend(
                bytes::le_n(data + position, offset_size), offset_size * 8);
            position += offset_size;
            if ((delta > 0 && lcn > INT64_MAX - delta) ||
                (delta < 0 && lcn < INT64_MIN - delta)) {
                error = "LCN delta overflows";
                return false;
            }
            lcn += delta;
            if (lcn < 0) {
                error = "runlist produces a negative LCN";
                return false;
            }
            run.lcn = static_cast<uint64_t>(lcn);
        }

        uint64_t next_vcn = 0;
        if (!checked::add(vcn, clusters, next_vcn)) {
            error = "VCN range overflows";
            return false;
        }
        runs.push_back(run);
        vcn = next_vcn;

        if (runs.size() > kMaxRuns) {
            error = "runlist has too many fragments";
            return false;
        }
    }

    if (runs.empty() && length != 0) {
        error = "runlist contains no runs";
        return false;
    }
    if (!terminated && position == length) {
        // Some writers omit the terminator when the attribute ends exactly at
        // the last run.  Accept that, but only if at least one run was decoded.
        if (runs.empty()) {
            error = "unterminated empty runlist";
            return false;
        }
    }
    return true;
}

uint64_t total_clusters(const std::vector<Run>& runs) {
    if (runs.empty()) {
        return 0;
    }
    return runs.back().vcn_end() - runs.front().vcn;
}

bool vcn_to_lcn(const std::vector<Run>& runs, uint64_t vcn, uint64_t& lcn,
                bool& sparse) {
    for (const Run& run : runs) {
        if (vcn >= run.vcn && vcn < run.vcn_end()) {
            sparse = run.sparse;
            if (!run.sparse) {
                lcn = run.lcn + (vcn - run.vcn);
            } else {
                lcn = 0;
            }
            return true;
        }
    }
    return false;
}

}  // namespace diskreco::ntfs
