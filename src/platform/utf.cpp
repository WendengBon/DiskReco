// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "platform/utf.h"

#include <windows.h>

#include <cstdio>

namespace diskreco::utf {
namespace {

constexpr wchar_t kReplacement = 0xFFFD;

}  // namespace

std::string narrow(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                             static_cast<int>(text.size()), nullptr, 0,
                                             nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                          &out[0], needed, nullptr, nullptr);
    return out;
}

std::wstring widen(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_UTF8, 0, text.data(),
                                              static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                          &out[0], needed);
    return out;
}

std::wstring utf16le_to_wstring(const uint8_t* data, size_t byte_length) {
    std::wstring out;
    if (data == nullptr) {
        return out;
    }
    const size_t units = byte_length / 2;
    out.reserve(units);
    for (size_t i = 0; i < units; ++i) {
        const uint16_t unit = static_cast<uint16_t>(data[2 * i]) |
                              static_cast<uint16_t>(static_cast<uint16_t>(data[2 * i + 1]) << 8);
        if (unit >= 0xD800 && unit <= 0xDBFF) {
            if (i + 1 < units) {
                const uint16_t low = static_cast<uint16_t>(data[2 * (i + 1)]) |
                                     static_cast<uint16_t>(
                                         static_cast<uint16_t>(data[2 * (i + 1) + 1]) << 8);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    // The host wchar_t is 16-bit on Windows; keep the pair intact.
                    out.push_back(static_cast<wchar_t>(unit));
                    out.push_back(static_cast<wchar_t>(low));
                    ++i;
                    continue;
                }
            }
            out.push_back(kReplacement);
        } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
            out.push_back(kReplacement);
        } else {
            out.push_back(static_cast<wchar_t>(unit));
        }
    }
    return out;
}

std::string utf16le_to_utf8(const uint8_t* data, size_t byte_length) {
    return wstring_to_utf8(utf16le_to_wstring(data, byte_length));
}

std::string wstring_to_utf8(const std::wstring& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        uint32_t cp = static_cast<uint32_t>(static_cast<uint16_t>(text[i]));
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < text.size()) {
                const uint32_t low = static_cast<uint16_t>(text[i + 1]);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                } else {
                    cp = 0xFFFD;
                }
            } else {
                cp = 0xFFFD;
            }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }

        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

std::string wstring_to_utf16le(const std::wstring& text) {
    std::string out;
    out.resize(text.size() * 2);
    for (size_t i = 0; i < text.size(); ++i) {
        const uint16_t unit = static_cast<uint16_t>(text[i]);
        out[2 * i] = static_cast<char>(unit & 0xFF);
        out[2 * i + 1] = static_cast<char>((unit >> 8) & 0xFF);
    }
    return out;
}

std::string json_escape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                    out += buffer;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

}  // namespace diskreco::utf
