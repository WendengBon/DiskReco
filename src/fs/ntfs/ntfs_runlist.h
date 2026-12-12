// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// NTFS data run decoding.  A runlist maps a virtual cluster number (VCN) range
// to a logical cluster number (LCN), or marks it sparse.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diskreco::ntfs {

struct Run {
    uint64_t vcn = 0;        // starting virtual cluster
    uint64_t lcn = 0;        // starting logical cluster (undefined for sparse)
    uint64_t clusters = 0;   // run length
    bool sparse = false;

    uint64_t vcn_end() const { return vcn + clusters; }
};

// Decodes a runlist following an NTFS non-resident attribute header.
// Returns false on structural errors.  A zero header is the terminator.
bool decode_runlist(const uint8_t* data, size_t length, uint64_t start_vcn,
                    std::vector<Run>& runs, std::string& error);

// Total clusters covered by the runs (including sparse holes).
uint64_t total_clusters(const std::vector<Run>& runs);

// Maps a VCN to an LCN.  Returns false when the VCN is not covered.
bool vcn_to_lcn(const std::vector<Run>& runs, uint64_t vcn, uint64_t& lcn,
                bool& sparse);

}  // namespace diskreco::ntfs
