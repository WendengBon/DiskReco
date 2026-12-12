// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "platform/win_error.h"

#include "platform/utf.h"

#include <cstdio>

namespace diskreco {

std::wstring format_win32_error(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                        FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = ::FormatMessageW(
        flags, nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring message;
    if (length != 0 && buffer != nullptr) {
        message.assign(buffer, length);
        while (!message.empty() &&
               (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ')) {
            message.pop_back();
        }
    }
    if (buffer != nullptr) {
        ::LocalFree(buffer);
    }
    if (message.empty()) {
        message = L"unknown error";
    }
    return message;
}

std::wstring last_error_message() {
    return format_win32_error(::GetLastError());
}

std::string last_error_utf8() {
    return utf::narrow(last_error_message());
}

std::wstring append_error(const std::wstring& prefix, DWORD code) {
    wchar_t number[32];
    std::swprintf(number, sizeof(number) / sizeof(number[0]), L"%lu",
                  static_cast<unsigned long>(code));
    return prefix + L" (error " + number + L": " + format_win32_error(code) + L")";
}

}  // namespace diskreco
