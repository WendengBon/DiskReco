// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#pragma once

#include <windows.h>

#include <string>

namespace diskreco {

// Formats a Win32 error code using FormatMessageW, stripping trailing CR/LF.
std::wstring format_win32_error(DWORD code);

// Formats GetLastError() for the current thread.
std::wstring last_error_message();

// UTF-8 convenience wrapper used by parsers, which report std::string errors.
std::string last_error_utf8();

// Appends " (error N: text)" to a caller-provided message.
std::wstring append_error(const std::wstring& prefix, DWORD code);

}  // namespace diskreco
