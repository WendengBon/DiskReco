// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#pragma once

#include <cstdint>
#include <string>

namespace diskreco {

enum class SameDisk {
    Different,  // Safe: recover to another physical disk (or the source is an image file).
    Same,       // Refuse by default: writing would target the disk being read.
    Unknown     // Could not determine; caller should warn and require an explicit flag.
};

// True when `output_directory` and `source_path` share a physical drive.
SameDisk compare_output_disk(const std::wstring& source_path,
                             const std::wstring& output_directory,
                             std::wstring& detail);

}  // namespace diskreco
