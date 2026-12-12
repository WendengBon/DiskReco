// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "fs/fat/fat_dir.h"

#include "core/bytes.h"
#include "platform/utf.h"

#include <windows.h>

#include <algorithm>
#include <cstring>

namespace diskreco::fat {
namespace {

constexpr uint8_t kAttrReadOnly = 0x01;
constexpr uint8_t kAttrHidden = 0x02;
constexpr uint8_t kAttrSystem = 0x04;
constexpr uint8_t kAttrVolumeLabel = 0x08;
constexpr uint8_t kAttrDirectory = 0x10;
constexpr uint8_t kAttrArchive = 0x20;
constexpr uint8_t kAttrLongName = 0x0F;

struct LfnPart {
    uint8_t ordinal = 0;
    bool last = false;
    uint8_t checksum = 0;
    uint16_t chars[13] = {};
};

std::wstring decode_oem(const uint8_t* data, size_t length) {
    if (length == 0) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_OEMCP, 0,
                                              reinterpret_cast<const char*>(data),
                                              static_cast<int>(length), nullptr, 0);
    if (needed <= 0) {
        std::wstring fallback;
        for (size_t i = 0; i < length; ++i) {
            fallback.push_back(data[i] < 0x80 ? static_cast<wchar_t>(data[i]) : L'?');
        }
        return fallback;
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_OEMCP, 0, reinterpret_cast<const char*>(data),
                          static_cast<int>(length), &out[0], needed);
    return out;
}

std::wstring trim_right(const std::wstring& text) {
    size_t end = text.size();
    while (end > 0 && text[end - 1] == L' ') {
        --end;
    }
    return text.substr(0, end);
}

std::wstring decode_short_name(const uint8_t* entry, bool deleted) {
    uint8_t raw[11];
    std::memcpy(raw, entry, 11);

    uint8_t first = raw[0];
    wchar_t first_char = 0;
    if (first == 0x05) {
        first_char = static_cast<wchar_t>(0xE5);  // KANJI escape
    } else if (deleted || first == 0xE5) {
        first_char = L'_';  // actual character was overwritten by 0xE5
    } else if (first >= 0x20) {
        first_char = static_cast<wchar_t>(first);
    }

    const bool lower_base = (entry[12] & 0x08) != 0;
    const bool lower_ext = (entry[12] & 0x10) != 0;

    std::wstring base = decode_oem(raw + 1, 7);
    if (lower_base) {
        for (wchar_t& c : base) {
            c = static_cast<wchar_t>(::towlower(c));
        }
    }
    base = trim_right(base);
    if (first_char != 0) {
        base.insert(base.begin(), first_char);
    }

    std::wstring ext = decode_oem(raw + 8, 3);
    if (lower_ext) {
        for (wchar_t& c : ext) {
            c = static_cast<wchar_t>(::towlower(c));
        }
    }
    ext = trim_right(ext);

    std::wstring name = base;
    if (!ext.empty()) {
        name.push_back(L'.');
        name += ext;
    }
    return name;
}

bool decode_lfn(const std::vector<LfnPart>& parts, const uint8_t short_name[11],
                std::wstring& out) {
    if (parts.empty()) {
        return false;
    }
    const uint8_t expected = short_name_checksum(short_name);
    for (const LfnPart& part : parts) {
        if (part.checksum != expected) {
            return false;
        }
    }

    std::vector<LfnPart> sorted = parts;
    std::sort(sorted.begin(), sorted.end(),
              [](const LfnPart& a, const LfnPart& b) { return a.ordinal < b.ordinal; });

    if (sorted.front().ordinal != 1 || !sorted.back().last) {
        return false;
    }
    for (size_t i = 0; i < sorted.size(); ++i) {
        if (sorted[i].ordinal != i + 1) {
            return false;
        }
    }

    out.clear();
    for (const LfnPart& part : sorted) {
        for (uint16_t unit : part.chars) {
            if (unit == 0x0000 || unit == 0xFFFF) {
                return !out.empty();
            }
            out.push_back(static_cast<wchar_t>(unit));
        }
    }
    return !out.empty();
}

}  // namespace

uint8_t short_name_checksum(const uint8_t short_name[11]) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; ++i) {
        sum = static_cast<uint8_t>(((sum & 1) ? 0x80 : 0) + (sum >> 1) + short_name[i]);
    }
    return sum;
}

bool is_dot_entry(const DirEntry& entry) {
    return entry.directory &&
           (entry.name == L"." || entry.name == L".." ||
            entry.short_name == L"." || entry.short_name == L"..");
}

bool parse_directory(const uint8_t* data, size_t length,
                     std::vector<DirEntry>& entries, std::string& error) {
    entries.clear();
    if (data == nullptr && length != 0) {
        error = "null directory buffer";
        return false;
    }
    if (length % 32 != 0) {
        error = "directory stream size is not a multiple of 32";
        return false;
    }

    std::vector<LfnPart> lfn_parts;
    for (size_t offset = 0; offset + 32 <= length; offset += 32) {
        const uint8_t* raw = data + offset;
        if (raw[0] == 0x00) {
            break;  // end of directory
        }
        if (raw[0] == 0xE5) {
            // A deleted LFN entry has lost its sequence number and cannot be
            // ordered reliably.  Discard any pending fragments.
            lfn_parts.clear();
            // A deleted short entry is handled below, but its attribute byte is
            // still valid; LFN entries themselves use attribute 0x0F.
            if (raw[11] == static_cast<uint8_t>(kAttrLongName)) {
                continue;
            }
        }

        const uint8_t attributes = raw[11];
        if (attributes == kAttrLongName) {
            const uint8_t sequence = raw[0];
            LfnPart part;
            part.ordinal = sequence & 0x3F;
            part.last = (sequence & 0x40) != 0;
            part.checksum = raw[13];
            const size_t positions[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
            for (size_t i = 0; i < 13; ++i) {
                part.chars[i] = bytes::le16(raw + positions[i]);
            }
            if (part.ordinal >= 1 && part.ordinal <= 20) {
                lfn_parts.push_back(part);
            }
            continue;
        }

        if ((attributes & kAttrVolumeLabel) != 0 &&
            (attributes & kAttrDirectory) == 0) {
            lfn_parts.clear();
            continue;  // volume label, not a file
        }

        DirEntry entry;
        entry.attributes = attributes;
        entry.deleted = raw[0] == 0xE5;
        entry.directory = (attributes & kAttrDirectory) != 0;
        entry.volume_label = false;
        entry.entry_offset = offset;
        entry.raw_first_cluster = bytes::le16(raw + 26) |
                                  (static_cast<uint32_t>(bytes::le16(raw + 20)) << 16);
        entry.first_cluster = entry.raw_first_cluster;
        entry.size = bytes::le32(raw + 28);
        entry.short_name = decode_short_name(raw, entry.deleted);

        std::wstring long_name;
        if (decode_lfn(lfn_parts, raw, long_name)) {
            entry.name = long_name;
            entry.lfn_recovered = true;
        } else {
            entry.name = entry.short_name;
        }
        lfn_parts.clear();

        if (entry.name.empty()) {
            entry.name = entry.short_name.empty() ? L"?unnamed" : entry.short_name;
        }
        entries.push_back(std::move(entry));
    }
    return true;
}

}  // namespace diskreco::fat
