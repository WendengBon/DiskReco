// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Signature carving with a static, compile-time registry.
//
// Deliberate design constraint: there is no dynamic plugin ABI.  A loadable
// carver ABI would make the boundary between DiskReco and third-party modules
// legally ambiguous and would also be impossible to audit on Windows XP.  New
// formats are added as source and reviewed like any other code.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "fs/block_reader.h"

namespace diskreco::carve {

struct CarvedFile {
    std::string format;      // "JPEG", "PNG", "PDF", "ZIP"
    std::string extension;   // "jpg", ...
    uint64_t offset = 0;
    uint64_t size = 0;
    bool truncated = false;  // no end marker found; content is a best effort
};

struct Options {
    uint64_t start_offset = 0;
    uint64_t length = 0;             // 0 = to the end of the source
    uint64_t max_file_size = 256ull * 1024 * 1024;
    size_t max_files = 0;            // 0 = unlimited
    std::function<bool(uint64_t done, uint64_t total)> progress;
};

struct Stats {
    uint64_t bytes_scanned = 0;
    uint64_t candidates = 0;
    uint64_t files_found = 0;
    bool cancelled = false;
};

bool scan(BlockReader& reader, const Options& options, std::vector<CarvedFile>& files,
          Stats& stats, std::string& error, std::vector<std::string>& warnings);

}  // namespace diskreco::carve
