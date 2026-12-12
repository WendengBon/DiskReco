// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// "Do not write recovered data back onto the disk being recovered."
//
// A raw device path identifies a physical drive or a volume.  The output
// directory lives on a volume; IOCTL_STORAGE_GET_DEVICE_NUMBER maps either one
// to the physical drive that backs it.  If the numbers match, recovery would
// overwrite the very data it is reading (or the filesystem metadata it depends
// on).

#include "platform/same_disk.h"

#include "platform/disk_io.h"
#include "platform/utf.h"
#include "platform/win_error.h"

#include <windows.h>
#include <winioctl.h>

#include <cstdio>

namespace diskreco {
namespace {

bool query_device_number(const std::wstring& path, uint32_t& number,
                         std::wstring& detail) {
    HANDLE handle = ::CreateFileW(path.c_str(), 0,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD code = ::GetLastError();
        detail = append_error(L"Cannot query device '" + path + L"'", code);
        return false;
    }

    STORAGE_DEVICE_NUMBER info{};
    DWORD returned = 0;
    const BOOL ok = ::DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0,
                                      &info, sizeof(info), &returned, nullptr);
    const DWORD code = ok ? ERROR_SUCCESS : ::GetLastError();
    ::CloseHandle(handle);
    if (!ok) {
        detail = append_error(L"Cannot map '" + path + L"' to a physical drive", code);
        return false;
    }
    number = info.DeviceNumber;
    return true;
}

bool volume_device_number(wchar_t drive_letter, uint32_t& number, std::wstring& detail) {
    const std::wstring volume = std::wstring(L"\\\\.\\") + drive_letter + L":";
    return query_device_number(volume, number, detail);
}

}  // namespace

SameDisk compare_output_disk(const std::wstring& source_path,
                             const std::wstring& output_directory,
                             std::wstring& detail) {
    detail.clear();

    if (!is_device_path(source_path)) {
        detail = L"The source is an image file, not a raw device.";
        return SameDisk::Different;
    }

    uint32_t source_drive = 0;
    if (!query_device_number(source_path, source_drive, detail)) {
        // Access-denied on a physical drive is the common fallback; the path
        // itself still contains the drive number.
        uint32_t parsed = 0;
        if (!physical_drive_number_from_path(source_path, parsed)) {
            return SameDisk::Unknown;
        }
        source_drive = parsed;
        detail.clear();
    }

    wchar_t volume_root[MAX_PATH + 1] = {};
    if (!::GetVolumePathNameW(output_directory.c_str(), volume_root, MAX_PATH)) {
        const DWORD code = ::GetLastError();
        detail = append_error(L"Cannot resolve the volume for the output directory", code);
        return SameDisk::Unknown;
    }
    if (volume_root[0] == L'\0' || volume_root[1] != L':') {
        detail = L"The output directory is not on a local drive letter.";
        return SameDisk::Unknown;
    }

    uint32_t output_drive = 0;
    if (!volume_device_number(volume_root[0], output_drive, detail)) {
        return SameDisk::Unknown;
    }

    wchar_t message[160];
    std::swprintf(message, sizeof(message) / sizeof(message[0]),
                  L"Source physical drive %lu, output volume %ls is on physical drive %lu",
                  static_cast<unsigned long>(source_drive), volume_root,
                  static_cast<unsigned long>(output_drive));
    detail = message;

    return source_drive == output_drive ? SameDisk::Same : SameDisk::Different;
}

}  // namespace diskreco
