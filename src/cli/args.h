// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace diskreco::cli {

struct Options {
    std::string command;  // "info", "scan", "recover", "carve"
    std::wstring source;
    std::wstring output;
    std::wstring report;

    std::string fs = "auto";  // auto | ntfs | fat
    int partition = 0;        // 1-based index into the MBR partition list
    bool whole = false;

    bool have_offset = false;
    uint64_t offset = 0;
    bool have_length = false;
    uint64_t length = 0;

    bool include_directories = false;
    bool fat32_deep = false;
    uint64_t max_records = 0;
    size_t max_files = 0;
    uint64_t max_file_size = 256ull * 1024 * 1024;

    bool help = false;
    bool version = false;
};

bool parse_command_line(int argc, wchar_t** argv, Options& options,
                        std::string& error);

std::string usage_text();
std::string version_text();

}  // namespace diskreco::cli
