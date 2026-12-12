// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Thin, strictly read-only block device access.
//
// Invariants enforced by this layer:
//   * the handle is opened with GENERIC_READ only; there is no write API;
//   * a physical device is opened with FILE_SHARE_READ | FILE_SHARE_WRITE so
//     the volume stays mounted and the user's system keeps working;
//   * reads are split into sector-aligned requests and copied through a
//     bounce buffer.  XP-era raw device I/O rejects unaligned offsets even for
//     buffered handles, and filesystem parsers read arbitrary-sized records.

#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diskreco {

struct DiskInfo {
    std::wstring path;
    uint64_t size = 0;
    uint32_t sector_size = 512;
    bool device = false;
};

class Disk {
public:
    Disk() = default;
    ~Disk();

    Disk(const Disk&) = delete;
    Disk& operator=(const Disk&) = delete;
    Disk(Disk&& other) noexcept;
    Disk& operator=(Disk&& other) noexcept;

    // Opens an image file or a raw device path (for example
    // "\\\\.\\PhysicalDrive0") read-only.  Never requests write access.
    static bool open_read_only(const std::wstring& path, Disk& out, std::string& error);

    bool read(uint64_t offset, void* buffer, size_t length, std::string& error) const;

    bool is_open() const { return handle_ != INVALID_HANDLE_VALUE; }
    uint64_t size() const { return info_.size; }
    uint32_t sector_size() const { return info_.sector_size; }
    bool is_device() const { return info_.device; }
    const DiskInfo& info() const { return info_; }
    const std::wstring& path() const { return info_.path; }

    void close();

private:
    bool read_raw(uint64_t offset, void* buffer, size_t length, std::string& error) const;

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    DiskInfo info_;
    mutable std::vector<uint8_t> bounce_;
};

// True when the path is a Win32 device path rather than a regular image file.
bool is_device_path(const std::wstring& path);

// Best-effort mapping from a device path to a physical drive number.
bool physical_drive_number_from_path(const std::wstring& path, uint32_t& number);

}  // namespace diskreco
