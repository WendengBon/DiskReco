// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Filesystem probing at a given offset (a partition start or a whole-volume
// image).

#pragma once

#include <string>

#include "fs/block_reader.h"

namespace diskreco {

enum class FileSystemKind { Unknown, Ntfs, Fat12, Fat16, Fat32 };

struct FileSystemProbe {
    FileSystemKind kind = FileSystemKind::Unknown;
    std::string name;    // "NTFS", "FAT16", "FAT32", or "unknown"
    std::string detail;  // parse failure detail when unknown
};

bool probe_filesystem(BlockReader& reader, FileSystemProbe& probe,
                      std::string& error);

bool is_fat(FileSystemKind kind);

}  // namespace diskreco
