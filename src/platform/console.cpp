// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "platform/console.h"

#include "platform/utf.h"

#include <windows.h>

#include <algorithm>

namespace diskreco::console {
namespace {

bool is_console_handle(DWORD standard_handle) {
    const HANDLE handle = ::GetStdHandle(standard_handle);
    DWORD mode = 0;
    return handle != INVALID_HANDLE_VALUE && handle != nullptr &&
           ::GetConsoleMode(handle, &mode) != 0;
}

void write_handle(DWORD standard_handle, const void* data, size_t length,
                  bool wide) {
    const HANDLE handle = ::GetStdHandle(standard_handle);
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr) {
        return;
    }
    if (wide) {
        const wchar_t* text = static_cast<const wchar_t*>(data);
        size_t remaining = length / sizeof(wchar_t);
        while (remaining > 0) {
            const DWORD chunk = static_cast<DWORD>(
                std::min<size_t>(remaining, 8192));
            DWORD written = 0;
            if (!::WriteConsoleW(handle, text, chunk, &written, nullptr)) {
                break;
            }
            text += written;
            remaining -= written;
        }
        return;
    }
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    size_t remaining = length;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<size_t>(remaining, 8192));
        DWORD written = 0;
        if (!::WriteFile(handle, bytes, chunk, &written, nullptr)) {
            break;
        }
        bytes += written;
        remaining -= written;
    }
}

}  // namespace

bool stdout_is_console() {
    return is_console_handle(STD_OUTPUT_HANDLE);
}

bool stderr_is_console() {
    return is_console_handle(STD_ERROR_HANDLE);
}

void write_out(const std::wstring& text) {
    if (stdout_is_console()) {
        write_handle(STD_OUTPUT_HANDLE, text.data(),
                     text.size() * sizeof(wchar_t), true);
    } else {
        write_out_utf8(utf::wstring_to_utf8(text));
    }
}

void write_err(const std::wstring& text) {
    if (stderr_is_console()) {
        write_handle(STD_ERROR_HANDLE, text.data(),
                     text.size() * sizeof(wchar_t), true);
    } else {
        write_err_utf8(utf::wstring_to_utf8(text));
    }
}

void write_out_utf8(const std::string& text) {
    write_handle(STD_OUTPUT_HANDLE, text.data(), text.size(), false);
}

void write_err_utf8(const std::string& text) {
    write_handle(STD_ERROR_HANDLE, text.data(), text.size(), false);
}

}  // namespace diskreco::console
