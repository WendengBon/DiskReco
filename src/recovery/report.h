// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Machine-readable reports (UTF-8 JSON).  Reports contain user paths and result
// metadata only; they must never include build-tree or source-repository paths.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "recovery/recover.h"

namespace diskreco::recovery {

struct ReportMetadata {
    std::wstring source;
    std::string filesystem;  // "NTFS", "FAT16", ...
    std::string mode;        // "scan", "recover", "carve"
    std::string build;       // "xp-x86" or "development"
    int partition = 0;       // 0 = whole source
};

struct ReportSummary {
    uint64_t entries_found = 0;
    uint64_t files_recovered = 0;
    uint64_t files_partial = 0;
    uint64_t files_skipped = 0;
    uint64_t directories_created = 0;
    uint64_t bytes_written = 0;
};

bool write_json_report(const std::wstring& path, const ReportMetadata& metadata,
                       const std::vector<Record>& records,
                       const ReportSummary& summary, std::string& error);

}  // namespace diskreco::recovery
