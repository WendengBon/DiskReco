// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Output writer for recovered data.  All writes are confined to a caller-chosen
// root directory; names are sanitised, collisions get a numeric suffix, and
// existing files are never overwritten (CREATE_NEW).

#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace diskreco::recovery {

class FileHandle {
public:
    FileHandle() = default;
    ~FileHandle();
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    FileHandle(FileHandle&& other) noexcept;
    FileHandle& operator=(FileHandle&& other) noexcept;

    bool valid() const { return handle_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const { return handle_; }
    bool write(const void* data, size_t length, std::string& error);
    void close();

private:
    friend class Writer;
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

class Writer {
public:
    Writer() = default;

    // Creates the output root if necessary.  `root` must be a local path; it is
    // converted to an absolute path before use.
    bool open(const std::wstring& root, std::string& error);
    const std::wstring& root() const { return root_; }

    bool ensure_directory(const std::wstring& relative_path,
                          std::wstring& actual_path, std::string& error);

    bool create_file(const std::wstring& relative_path, FileHandle& out,
                     std::wstring& actual_path, std::string& error);

    std::wstring absolute_path(const std::wstring& relative_path) const;

private:
    bool ensure_parents(const std::wstring& relative_path, std::string& error);

    std::wstring root_;
};

}  // namespace diskreco::recovery
