// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "recovery/report.h"

#include "platform/utf.h"
#include "platform/win_error.h"
#include "recovery/recovery_writer.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>

namespace diskreco::recovery {
namespace {

std::string utc_timestamp() {
    SYSTEMTIME now{};
    ::GetSystemTime(&now);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth),
                  static_cast<unsigned>(now.wDay), static_cast<unsigned>(now.wHour),
                  static_cast<unsigned>(now.wMinute),
                  static_cast<unsigned>(now.wSecond));
    return buffer;
}

void append_string(std::string& out, const std::string& value) {
    out += '"';
    out += utf::json_escape(value);
    out += '"';
}

void append_key(std::string& out, const char* key, const std::string& value) {
    append_string(out, key);
    out += ':';
    append_string(out, value);
}

}  // namespace

bool write_json_report(const std::wstring& path, const ReportMetadata& metadata,
                       const std::vector<Record>& records,
                       const ReportSummary& summary, std::string& error) {
    std::string json;
    json.reserve(256 + records.size() * 220);
    json += "{\n";
    append_key(json, "tool", "DiskReco");
    json += ",\n";
    append_key(json, "version", DISKRECO_VERSION_STRING);
    json += ",\n";
    append_key(json, "build", metadata.build);
    json += ",\n";
    append_key(json, "mode", metadata.mode);
    json += ",\n";
    append_key(json, "source", utf::wstring_to_utf8(metadata.source));
    json += ",\n";
    append_key(json, "filesystem", metadata.filesystem);
    json += ",\n";
    json += "\"partition\":";
    json += std::to_string(metadata.partition);
    json += ",\n";
    append_key(json, "generated_utc", utc_timestamp());
    json += ",\n";
    json += "\"summary\":{";
    json += "\"entries_found\":" + std::to_string(summary.entries_found);
    json += ",\"files_recovered\":" + std::to_string(summary.files_recovered);
    json += ",\"files_partial\":" + std::to_string(summary.files_partial);
    json += ",\"files_skipped\":" + std::to_string(summary.files_skipped);
    json += ",\"directories_created\":" + std::to_string(summary.directories_created);
    json += ",\"bytes_written\":" + std::to_string(summary.bytes_written);
    json += "},\n";
    json += "\"entries\":[\n";

    for (size_t i = 0; i < records.size(); ++i) {
        const Record& record = records[i];
        json += "{";
        append_string(json, "category");
        json += ":";
        append_string(json, record.category);
        json += ",";
        append_string(json, "source_path");
        json += ":";
        append_string(json, utf::wstring_to_utf8(record.source_path));
        json += ",";
        append_string(json, "output_path");
        json += ":";
        append_string(json, utf::wstring_to_utf8(record.output_path));
        json += ",";
        append_string(json, "size");
        json += ":";
        json += std::to_string(record.size);
        json += ",";
        append_string(json, "status");
        json += ":";
        append_string(json, record.status);
        json += ",";
        append_string(json, "issue");
        json += ":";
        append_string(json, record.issue);
        json += "}";
        if (i + 1 != records.size()) {
            json += ",";
        }
        json += "\n";
    }
    json += "]\n}\n";

    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = utf::narrow(append_error(L"Cannot create report '" + path + L"'",
                                         ::GetLastError()));
        return false;
    }
    const char* data = json.data();
    size_t remaining = json.size();
    bool ok = true;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(remaining, 1024 * 1024));
        DWORD written = 0;
        if (!::WriteFile(handle, data, chunk, &written, nullptr) || written != chunk) {
            error = utf::narrow(append_error(L"Cannot write report '" + path + L"'",
                                             ::GetLastError()));
            ok = false;
            break;
        }
        data += chunk;
        remaining -= chunk;
    }
    ::CloseHandle(handle);
    return ok;
}

}  // namespace diskreco::recovery
