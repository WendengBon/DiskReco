// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/fs_detect.h"

#include "fs/fat/fat_boot.h"
#include "fs/ntfs/ntfs_boot.h"

namespace diskreco {

bool is_fat(FileSystemKind kind) {
    return kind == FileSystemKind::Fat12 || kind == FileSystemKind::Fat16 ||
           kind == FileSystemKind::Fat32;
}

bool probe_filesystem(BlockReader& reader, FileSystemProbe& probe,
                      std::string& error) {
    probe = FileSystemProbe{};
    if (reader.size() < 512) {
        error = "source is smaller than one sector";
        return false;
    }

    uint8_t boot[512];
    if (!reader.read(0, boot, sizeof(boot), error)) {
        return false;
    }

    if (ntfs::looks_like_ntfs(boot, sizeof(boot))) {
        ntfs::BootSector parsed;
        std::string parse_error;
        if (ntfs::parse_boot_sector(boot, sizeof(boot), parsed, parse_error)) {
            probe.kind = FileSystemKind::Ntfs;
            probe.name = "NTFS";
            probe.detail = "NTFS " + std::to_string(parsed.major_version) + "." +
                           std::to_string(parsed.minor_version);
            return true;
        }
        probe.detail = parse_error;
    }

    if (fat::looks_like_fat(boot, sizeof(boot))) {
        fat::BootSector parsed;
        std::string parse_error;
        if (fat::parse_boot_sector(boot, sizeof(boot), parsed, parse_error)) {
            switch (parsed.type) {
                case fat::FatType::Fat12:
                    probe.kind = FileSystemKind::Fat12;
                    probe.name = "FAT12";
                    break;
                case fat::FatType::Fat16:
                    probe.kind = FileSystemKind::Fat16;
                    probe.name = "FAT16";
                    break;
                case fat::FatType::Fat32:
                    probe.kind = FileSystemKind::Fat32;
                    probe.name = "FAT32";
                    break;
            }
            probe.detail = probe.name;
            return true;
        }
        probe.detail = parse_error;
    }

    probe.kind = FileSystemKind::Unknown;
    probe.name = "unknown";
    if (probe.detail.empty()) {
        probe.detail = "no recognized NTFS or FAT boot sector";
    }
    return true;
}

}  // namespace diskreco
