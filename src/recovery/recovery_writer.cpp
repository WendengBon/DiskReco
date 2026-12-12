// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "recovery/recovery_writer.h"

#include "platform/utf.h"
#include "platform/win_error.h"
#include "recovery/path_safety.h"

#include <algorithm>
#include <cstdio>

namespace diskreco::recovery {
namespace {

constexpr size_t kMaxPath = 259;  // MAX_PATH - 1, without the \\?\ prefix
constexpr size_t kWriteChunk = 1024 * 1024;

bool is_directory(const std::wstring& path) {
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::wstring parent_of(const std::wstring& relative_path) {
    const size_t slash = relative_path.find_last_of(L'\\');
    if (slash == std::wstring::npos) {
        return {};
    }
    return relative_path.substr(0, slash);
}

std::wstring leaf_of(const std::wstring& relative_path) {
    const size_t slash = relative_path.find_last_of(L'\\');
    return slash == std::wstring::npos ? relative_path
                                        : relative_path.substr(slash + 1);
}

std::wstring with_suffix(const std::wstring& relative_path, unsigned suffix) {
    if (suffix == 0) {
        return relative_path;
    }
    std::wstring base = relative_path;
    std::wstring extension;
    const size_t slash = base.find_last_of(L'\\');
    const size_t dot = base.find_last_of(L'.');
    if (dot != std::wstring::npos &&
        (slash == std::wstring::npos || dot > slash)) {
        extension = base.substr(dot);
        base.resize(dot);
    }
    return base + L" (" + std::to_wstring(suffix) + L")" + extension;
}

}  // namespace

FileHandle::~FileHandle() {
    close();
}

FileHandle::FileHandle(FileHandle&& other) noexcept : handle_(other.handle_) {
    other.handle_ = INVALID_HANDLE_VALUE;
}

FileHandle& FileHandle::operator=(FileHandle&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        other.handle_ = INVALID_HANDLE_VALUE;
    }
    return *this;
}

void FileHandle::close() {
    if (handle_ != INVALID_HANDLE_VALUE) {
        ::CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
}

bool FileHandle::write(const void* data, size_t length, std::string& error) {
    if (!valid()) {
        error = "output file is not open";
        return false;
    }
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    size_t remaining = length;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<size_t>(remaining, kWriteChunk));
        DWORD written = 0;
        if (!::WriteFile(handle_, bytes, chunk, &written, nullptr)) {
            error = utf::narrow(append_error(L"Write failed", ::GetLastError()));
            return false;
        }
        if (written != chunk) {
            error = "short write to output file";
            return false;
        }
        bytes += chunk;
        remaining -= chunk;
    }
    return true;
}

bool Writer::open(const std::wstring& root, std::string& error) {
    wchar_t absolute[32768];
    const DWORD length = ::GetFullPathNameW(root.c_str(),
                                             sizeof(absolute) / sizeof(absolute[0]),
                                             absolute, nullptr);
    if (length == 0 || length >= sizeof(absolute) / sizeof(absolute[0])) {
        error = utf::narrow(append_error(L"Cannot resolve output path '" + root + L"'",
                                         ::GetLastError()));
        return false;
    }
    root_ = absolute;
    while (root_.size() > 3 && (root_.back() == L'\\' || root_.back() == L'/')) {
        root_.pop_back();
    }
    if (root_.size() + 2 >= kMaxPath) {
        error = "The output path is too long. Choose a shorter directory.";
        return false;
    }

    // Create every missing component, not just the leaf: CTest and users often
    // pass .../test-output/fat16 where test-output does not exist yet.
    std::wstring current;
    size_t start = 0;
    if (root_.rfind(L"\\\\", 0) == 0) {
        // UNC: keep \\server\share as the root and create components after it.
        const size_t server = root_.find(L'\\', 2);
        if (server == std::wstring::npos) {
            error = "Invalid UNC output path.";
            return false;
        }
        size_t share = root_.find(L'\\', server + 1);
        if (share == std::wstring::npos) {
            share = root_.size();
        }
        current = root_.substr(0, share);
        start = share;
    } else if (root_.size() >= 2 && root_[1] == L':') {
        current = root_.substr(0, 2);
        start = 2;
        if (root_.size() >= 3 && root_[2] == L'\\') {
            current += L'\\';
            start = 3;
        } else {
            // A drive-relative path was normalized by GetFullPathNameW, but be
            // defensive: "C:" alone is not a directory we can write to.
            error = "The output path must include a directory.";
            return false;
        }
    }

    size_t position = start;
    while (position < root_.size()) {
        while (position < root_.size() &&
               (root_[position] == L'\\' || root_[position] == L'/')) {
            ++position;
        }
        const size_t begin = position;
        while (position < root_.size() && root_[position] != L'\\' &&
               root_[position] != L'/') {
            ++position;
        }
        if (begin == position) {
            break;
        }
        if (!current.empty() && current.back() != L'\\') {
            current += L'\\';
        }
        current += root_.substr(begin, position - begin);
        if (!::CreateDirectoryW(current.c_str(), nullptr)) {
            const DWORD code = ::GetLastError();
            if (code != ERROR_ALREADY_EXISTS || !is_directory(current)) {
                error = utf::narrow(append_error(L"Cannot create output directory '" +
                                                     current + L"'", code));
                return false;
            }
        }
    }

    if (!is_directory(root_)) {
        error = "The output path exists but is not a directory.";
        return false;
    }
    return true;
}

std::wstring Writer::absolute_path(const std::wstring& relative_path) const {
    return root_ + L"\\" + relative_path;
}

bool Writer::ensure_parents(const std::wstring& relative_path, std::string& error) {
    const std::wstring parent = parent_of(relative_path);
    if (parent.empty()) {
        return true;
    }
    std::wstring current = root_;
    for (const std::wstring& part : split_relative_path(parent)) {
        current += L"\\";
        current += part;
        if (current.size() >= kMaxPath) {
            error = "Recovered path exceeds the Windows XP path limit.";
            return false;
        }
        if (!::CreateDirectoryW(current.c_str(), nullptr)) {
            const DWORD code = ::GetLastError();
            if (code != ERROR_ALREADY_EXISTS || !is_directory(current)) {
                error = utf::narrow(append_error(L"Cannot create directory '" + current + L"'",
                                                 code));
                return false;
            }
        }
    }
    return true;
}

bool Writer::ensure_directory(const std::wstring& relative_path,
                              std::wstring& actual_path, std::string& error) {
    std::wstring safe = sanitize_relative_path(relative_path);
    safe = limit_path_length(safe, kMaxPath, root_.size());
    if (!is_safe_relative_path(safe)) {
        error = "Refusing an unsafe output path.";
        return false;
    }

    std::wstring current = root_;
    for (const std::wstring& part : split_relative_path(safe)) {
        current += L"\\";
        current += part;
        if (current.size() >= kMaxPath) {
            error = "Recovered path exceeds the Windows XP path limit.";
            return false;
        }
        if (!::CreateDirectoryW(current.c_str(), nullptr)) {
            const DWORD code = ::GetLastError();
            if (code != ERROR_ALREADY_EXISTS || !is_directory(current)) {
                error = utf::narrow(append_error(L"Cannot create directory '" + current + L"'",
                                                 code));
                return false;
            }
        }
    }
    actual_path = current;
    return true;
}

bool Writer::create_file(const std::wstring& relative_path, FileHandle& out,
                         std::wstring& actual_path, std::string& error) {
    out.close();
    std::wstring safe = sanitize_relative_path(relative_path);
    safe = limit_path_length(safe, kMaxPath, root_.size());
    if (!is_safe_relative_path(safe)) {
        error = "Refusing an unsafe output path.";
        return false;
    }
    if (leaf_of(safe).empty()) {
        safe += L"\\recovered_file";
    }
    if (!ensure_parents(safe, error)) {
        return false;
    }

    for (unsigned suffix = 0; suffix < 1000; ++suffix) {
        const std::wstring candidate = with_suffix(safe, suffix);
        const std::wstring absolute = absolute_path(candidate);
        if (absolute.size() >= kMaxPath) {
            error = "Recovered path exceeds the Windows XP path limit.";
            return false;
        }
        HANDLE handle = ::CreateFileW(absolute.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            out.handle_ = handle;
            actual_path = absolute;
            return true;
        }
        const DWORD code = ::GetLastError();
        if (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS) {
            continue;
        }
        error = utf::narrow(append_error(L"Cannot create output file '" + absolute + L"'",
                                         code));
        return false;
    }
    error = "Could not find an unused output file name.";
    return false;
}

}  // namespace diskreco::recovery
