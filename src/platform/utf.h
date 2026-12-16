// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
// UTF-8/UTF-16 conversion helpers.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace diskreco::utf {

std::string narrow(const std::wstring& text);
std::wstring widen(const std::string& text);

// Decodes UTF-16LE, replacing unpaired surrogates with U+FFFD.
std::wstring utf16le_to_wstring(const uint8_t* data, size_t byte_length);

// Same, but encoded as UTF-8.
std::string utf16le_to_utf8(const uint8_t* data, size_t byte_length);

// Encodes a wstring as UTF-8, replacing unpaired surrogates.
std::string wstring_to_utf8(const std::wstring& text);

// Encodes a wstring as little-endian UTF-16 without a BOM.
std::string wstring_to_utf16le(const std::wstring& text);

// Escapes a UTF-8 string for JSON output (quotes, backslashes, control chars).
std::string json_escape(const std::string& text);

}  // namespace diskreco::utf
