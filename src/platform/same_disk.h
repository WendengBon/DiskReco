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

// Compares the physical drive that hosts `output_directory` with the physical
// drive referenced by `source_path`.  Only meaningful for raw device sources:
// recovering from an image file to any directory is fine, including the same
// disk that stores the image.
SameDisk compare_output_disk(const std::wstring& source_path,
                             const std::wstring& output_directory,
                             std::wstring& detail);

}  // namespace diskreco
