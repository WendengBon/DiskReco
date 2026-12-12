// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "fs/ntfs/ntfs_runlist.h"

#include <vector>

using namespace diskreco;

TEST(runlist_decodes_mapped_and_sparse_runs) {
    const uint8_t runlist[] = {
        0x21, 0x03, 0x05, 0x00,  // 3 clusters at LCN 5
        0x11, 0x02, 0x02,        // 2 clusters at LCN 7 (delta +2)
        0x01, 0x04,              // 4 sparse clusters
        0x00                     // terminator
    };
    std::vector<ntfs::Run> runs;
    std::string error;
    CHECK(ntfs::decode_runlist(runlist, sizeof(runlist), 0, runs, error));
    CHECK_EQ(runs.size(), 3u);
    CHECK_EQ(runs[0].vcn, 0u);
    CHECK_EQ(runs[0].lcn, 5u);
    CHECK_EQ(runs[0].clusters, 3u);
    CHECK_EQ(runs[1].vcn, 3u);
    CHECK_EQ(runs[1].lcn, 7u);
    CHECK_EQ(runs[1].clusters, 2u);
    CHECK_EQ(runs[2].vcn, 5u);
    CHECK(runs[2].sparse);
    CHECK_EQ(runs[2].clusters, 4u);
    CHECK_EQ(ntfs::total_clusters(runs), 9u);
}

TEST(runlist_negative_lcn_delta) {
    const uint8_t runlist[] = {
        0x21, 0x02, 0x10, 0x00,  // 2 clusters at LCN 16
        0x11, 0x01, 0xF0,        // 1 cluster at LCN 0? delta -16 => LCN 0 invalid? accepted
        0x00};
    std::vector<ntfs::Run> runs;
    std::string error;
    CHECK(ntfs::decode_runlist(runlist, sizeof(runlist), 0, runs, error));
    CHECK_EQ(runs.size(), 2u);
    CHECK_EQ(runs[1].lcn, 0u);
}

TEST(runlist_rejects_bad_width) {
    const uint8_t runlist[] = {0x09, 0x00};
    std::vector<ntfs::Run> runs;
    std::string error;
    CHECK(!ntfs::decode_runlist(runlist, sizeof(runlist), 0, runs, error));
}

TEST(runlist_rejects_negative_lcn) {
    const uint8_t runlist[] = {
        0x11, 0x01, 0xFF,  // LCN -1
        0x00};
    std::vector<ntfs::Run> runs;
    std::string error;
    CHECK(!ntfs::decode_runlist(runlist, sizeof(runlist), 0, runs, error));
}

TEST(runlist_maps_vcn) {
    std::vector<ntfs::Run> runs;
    ntfs::Run run;
    run.vcn = 10;
    run.lcn = 100;
    run.clusters = 5;
    runs.push_back(run);
    run.vcn = 20;
    run.lcn = 0;
    run.clusters = 5;
    run.sparse = true;
    runs.push_back(run);

    uint64_t lcn = 0;
    bool sparse = false;
    CHECK(ntfs::vcn_to_lcn(runs, 12, lcn, sparse));
    CHECK(!sparse);
    CHECK_EQ(lcn, 102u);

    CHECK(ntfs::vcn_to_lcn(runs, 22, lcn, sparse));
    CHECK(sparse);

    CHECK(!ntfs::vcn_to_lcn(runs, 18, lcn, sparse));
}
