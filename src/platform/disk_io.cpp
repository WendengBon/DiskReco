// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "platform/disk_io.h"

#include "core/bytes.h"
#include "core/checked.h"
#include "platform/utf.h"
#include "platform/win_error.h"

#include <winioctl.h>

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <cstring>

namespace diskreco {
namespace {

constexpr size_t kReadChunk = 1024 * 1024;

bool fail(std::string& error, const std::wstring& message) {
    error = utf::narrow(message);
    return false;
}

std::wstring lower_ascii(std::wstring text) {
    for (wchar_t& c : text) {
        c = static_cast<wchar_t>(::towlower(c));
    }
    return text;
}

bool query_geometry(HANDLE handle, uint32_t& sector_size) {
    DISK_GEOMETRY geometry{};
    DWORD returned = 0;
    if (!::DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0,
                           &geometry, sizeof(geometry), &returned, nullptr)) {
        return false;
    }
    if (geometry.BytesPerSector < 512 || geometry.BytesPerSector > 4096 ||
        !bytes::is_power_of_two(geometry.BytesPerSector)) {
        return false;
    }
    sector_size = geometry.BytesPerSector;
    return true;
}

bool query_device_length(HANDLE handle, uint64_t& length) {
#ifdef IOCTL_DISK_GET_LENGTH_INFO
    GET_LENGTH_INFORMATION info{};
    DWORD returned = 0;
    if (::DeviceIoControl(handle, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &info,
                          sizeof(info), &returned, nullptr)) {
        if (info.Length.QuadPart > 0) {
            length = static_cast<uint64_t>(info.Length.QuadPart);
            return true;
        }
    }
#endif
    DISK_GEOMETRY geometry{};
    DWORD geometry_returned = 0;
    if (!::DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY, nullptr, 0,
                           &geometry, sizeof(geometry), &geometry_returned, nullptr)) {
        return false;
    }
    const uint64_t cylinders = static_cast<uint64_t>(geometry.Cylinders.QuadPart);
    const uint64_t total = cylinders * geometry.TracksPerCylinder *
                           geometry.SectorsPerTrack * geometry.BytesPerSector;
    if (total == 0) {
        return false;
    }
    length = total;
    return true;
}

}  // namespace

bool is_device_path(const std::wstring& path) {
    const std::wstring lowered = lower_ascii(path);
    return lowered.rfind(L"\\\\.\\", 0) == 0 || lowered.rfind(L"\\\\?\\", 0) == 0;
}

bool physical_drive_number_from_path(const std::wstring& path, uint32_t& number) {
    const std::wstring lowered = lower_ascii(path);

    const wchar_t* physical = L"physicaldrive";
    size_t position = lowered.find(physical);
    if (position == std::wstring::npos) {
        position = lowered.find(L"harddisk");
        if (position == std::wstring::npos) {
            return false;
        }
        position += 8;  // strlen("harddisk")
    } else {
        position += 13;  // strlen("physicaldrive")
    }

    if (position >= lowered.size() || lowered[position] < L'0' || lowered[position] > L'9') {
        return false;
    }
    uint64_t value = 0;
    while (position < lowered.size() && lowered[position] >= L'0' &&
           lowered[position] <= L'9') {
        value = value * 10 + static_cast<uint32_t>(lowered[position] - L'0');
        if (value > 0xFFFFFFFFull) {
            return false;
        }
        ++position;
    }
    number = static_cast<uint32_t>(value);
    return true;
}

Disk::~Disk() {
    close();
}

Disk::Disk(Disk&& other) noexcept
    : handle_(other.handle_),
      info_(std::move(other.info_)),
      bounce_(std::move(other.bounce_)) {
    other.handle_ = INVALID_HANDLE_VALUE;
}

Disk& Disk::operator=(Disk&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        info_ = std::move(other.info_);
        bounce_ = std::move(other.bounce_);
        other.handle_ = INVALID_HANDLE_VALUE;
    }
    return *this;
}

void Disk::close() {
    if (handle_ != INVALID_HANDLE_VALUE) {
        ::CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
}

bool Disk::open_read_only(const std::wstring& path, Disk& out, std::string& error) {
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ, share, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD code = ::GetLastError();
        std::wstring message = append_error(L"Cannot open '" + path + L"' read-only", code);
        if (code == ERROR_ACCESS_DENIED) {
            message += L". Raw device access requires administrator rights; image files "
                       L"do not. Run DiskReco elevated only when reading a physical drive.";
        } else if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
            message += L". Check the path; physical drives use the form "
                       L"\\\\.\\PhysicalDrive0.";
        }
        return fail(error, message);
    }

    Disk disk;
    disk.handle_ = handle;
    disk.info_.path = path;
    disk.info_.device = is_device_path(path);

    if (disk.info_.device) {
        uint32_t sector = 512;
        if (query_geometry(handle, sector)) {
            disk.info_.sector_size = sector;
        }
        uint64_t length = 0;
        if (query_device_length(handle, length)) {
            disk.info_.size = length;
        }
    } else {
        LARGE_INTEGER size{};
        if (!::GetFileSizeEx(handle, &size) || size.QuadPart < 0) {
            const DWORD code = ::GetLastError();
            ::CloseHandle(handle);
            return fail(error, append_error(L"Cannot determine the size of '" + path + L"'", code));
        }
        disk.info_.size = static_cast<uint64_t>(size.QuadPart);
        disk.info_.sector_size = 512;
    }

    if (disk.info_.size == 0) {
        ::CloseHandle(handle);
        error = "The source is empty or its size could not be determined.";
        return false;
    }

    out = std::move(disk);
    return true;
}

bool Disk::read_raw(uint64_t offset, void* buffer, size_t length, std::string& error) const {
    uint8_t* destination = static_cast<uint8_t*>(buffer);
    size_t remaining = length;
    while (remaining > 0) {
        const size_t chunk = std::min(remaining, kReadChunk);
        LARGE_INTEGER position{};
        position.QuadPart = static_cast<LONGLONG>(offset);
        if (!::SetFilePointerEx(handle_, position, nullptr, FILE_BEGIN)) {
            return fail(error, append_error(L"Seek failed on '" + info_.path + L"'",
                                            ::GetLastError()));
        }
        DWORD read = 0;
        if (!::ReadFile(handle_, destination, static_cast<DWORD>(chunk), &read, nullptr)) {
            return fail(error, append_error(L"Read failed on '" + info_.path + L"'",
                                            ::GetLastError()));
        }
        if (read != chunk) {
            wchar_t message[128];
            std::swprintf(message, sizeof(message) / sizeof(message[0]),
                          L"Short read on '%ls' at offset %llu (%lu of %lu bytes)",
                          info_.path.c_str(),
                          static_cast<unsigned long long>(offset),
                          static_cast<unsigned long>(read),
                          static_cast<unsigned long>(chunk));
            return fail(error, message);
        }
        destination += chunk;
        offset += chunk;
        remaining -= chunk;
    }
    return true;
}

bool Disk::read(uint64_t offset, void* buffer, size_t length, std::string& error) const {
    if (length == 0) {
        return true;
    }
    if (!is_open()) {
        error = "Disk is not open.";
        return false;
    }
    if (!bytes::range_within(offset, length, info_.size)) {
        wchar_t message[160];
        std::swprintf(message, sizeof(message) / sizeof(message[0]),
                      L"Read outside the source: offset %llu length %llu, source size %llu",
                      static_cast<unsigned long long>(offset),
                      static_cast<unsigned long long>(length),
                      static_cast<unsigned long long>(info_.size));
        return fail(error, message);
    }

    if (!info_.device) {
        return read_raw(offset, buffer, length, error);
    }

    const uint64_t alignment = info_.sector_size;
    uint64_t start = offset & ~(alignment - 1);
    uint64_t end = 0;
    if (!checked::add(offset, static_cast<uint64_t>(length), end)) {
        error = "Read range overflows.";
        return false;
    }
    uint64_t padded_end = 0;
    if (!checked::align_up(end, alignment, padded_end)) {
        error = "Read range overflows.";
        return false;
    }
    padded_end = std::min(padded_end, info_.size);
    const size_t span = static_cast<size_t>(padded_end - start);
    if (span < length) {
        error = "Aligned read span is smaller than the requested length.";
        return false;
    }

    bounce_.resize(span);
    if (!read_raw(start, bounce_.data(), span, error)) {
        return false;
    }
    std::memcpy(buffer, bounce_.data() + static_cast<size_t>(offset - start), length);
    return true;
}

}  // namespace diskreco
