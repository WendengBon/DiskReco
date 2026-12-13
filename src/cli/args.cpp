// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "cli/args.h"

#include "platform/utf.h"

#include <cerrno>
#include <cstdlib>
#include <cwchar>
#include <cwctype>

namespace diskreco::cli {
namespace {

bool parse_u64(const std::wstring& text, uint64_t& value) {
    if (text.empty()) {
        return false;
    }
    std::wstring number = text;
    uint64_t multiplier = 1;
    const wchar_t suffix = static_cast<wchar_t>(::towupper(number.back()));
    if (suffix == L'K' || suffix == L'M' || suffix == L'G' || suffix == L'T') {
        multiplier = suffix == L'K'   ? 1024ull
                     : suffix == L'M' ? 1024ull * 1024
                     : suffix == L'G' ? 1024ull * 1024 * 1024
                                      : 1024ull * 1024 * 1024 * 1024;
        number.pop_back();
    }
    if (number.empty() || number[0] == L'-') {
        return false;
    }
    wchar_t* end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::wcstoull(number.c_str(), &end, 0);
    if (errno != 0 || end == number.c_str() || *end != L'\0') {
        return false;
    }
    if (parsed > UINT64_MAX / multiplier) {
        return false;
    }
    value = static_cast<uint64_t>(parsed) * multiplier;
    return true;
}

bool require_value(int argc, wchar_t** argv, int& index, std::wstring& out,
                   std::string& error, const char* option) {
    if (index + 1 >= argc) {
        error = std::string("missing value for ") + option;
        return false;
    }
    out = argv[++index];
    return true;
}

}  // namespace

std::string usage_text() {
    return
        "DiskReco - read-only deleted-file recovery for NTFS/FAT\n"
        "\n"
        "Usage:\n"
        "  diskreco info    [options] <source>\n"
        "  diskreco scan    [options] <source>\n"
        "  diskreco recover [options] <source> --output <dir>\n"
        "  diskreco carve   [options] <source> --output <dir>\n"
        "\n"
        "Source:\n"
        "  A disk image file, or a raw device such as \\\\.\\PhysicalDrive0.\n"
        "  Raw devices require administrator rights; image files do not.\n"
        "  For a physical drive, right-click DiskReco and choose 'Run as administrator'.\n"
        "\n"
        "Options:\n"
        "  --partition <n>       Use MBR partition n (1-based)\n"
        "  --offset <bytes>      Treat this byte offset as the filesystem start\n"
        "  --length <bytes>      Limit the selected extent\n"
        "  --whole               Ignore the partition table and use the whole source\n"
        "  --fs <auto|ntfs|fat>  Override filesystem detection (default: auto)\n"
        "  --output, -o <dir>    Output directory (recover/carve; must be another disk)\n"
        "  --report <file>       Write a UTF-8 JSON report\n"
        "  --include-dirs        Also report deleted directories\n"
        "  --fat32-deep          Try FAT32 high-16-bit cluster candidates when the\n"
        "                        deleted entry's high word was cleared (low confidence)\n"
        "  --max-records <n>     Scan at most n $MFT records (NTFS)\n"
        "  --max-files <n>       Carve at most n files\n"
        "  --max-file-size <n>   Carve size cap per file (default 256M)\n"
        "  --help, -h            Show this help\n"
        "  --version             Show version information\n"
        "\n"
        "Legal: use DiskReco only on media you own or are explicitly authorized\n"
        "to examine. It never writes to the source, never bypasses encryption or\n"
        "access controls, and never accesses systems over a network.\n";
}

std::string version_text() {
    std::string text = std::string("DiskReco ") + DISKRECO_VERSION_STRING +
                       "\nLicense: AGPL-3.0-only (no warranty; see LICENSE)\n"
                       "Build: " +
                       DISKRECO_BUILD_LABEL + "\n";
    return text;
}

bool parse_command_line(int argc, wchar_t** argv, Options& options,
                        std::string& error) {
    options = Options{};
    if (argc <= 1) {
        options.help = true;
        return true;
    }

    const std::wstring first = argv[1];
    if (first == L"--help" || first == L"-h" || first == L"help") {
        options.help = true;
        return true;
    }
    if (first == L"--version" || first == L"version") {
        options.version = true;
        return true;
    }

    if (first == L"info" || first == L"scan" || first == L"recover" ||
        first == L"carve") {
        options.command = utf::narrow(first);
    } else {
        error = "unknown command '" + utf::narrow(first) + "'";
        return false;
    }

    bool positional_output_allowed = options.command == "recover" ||
                                     options.command == "carve";
    bool have_output = false;

    for (int i = 2; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--help" || arg == L"-h") {
            options.help = true;
            return true;
        }
        if (arg == L"--version") {
            options.version = true;
            return true;
        }
        if (arg == L"--whole") {
            options.whole = true;
            continue;
        }
        if (arg == L"--include-dirs") {
            options.include_directories = true;
            continue;
        }
        if (arg == L"--fat32-deep") {
            options.fat32_deep = true;
            continue;
        }
        if (arg == L"--partition") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--partition")) {
                return false;
            }
            uint64_t number = 0;
            if (!parse_u64(value, number) || number == 0 || number > 128) {
                error = "invalid --partition value";
                return false;
            }
            options.partition = static_cast<int>(number);
            continue;
        }
        if (arg == L"--offset") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--offset")) {
                return false;
            }
            if (!parse_u64(value, options.offset)) {
                error = "invalid --offset value";
                return false;
            }
            options.have_offset = true;
            continue;
        }
        if (arg == L"--length") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--length")) {
                return false;
            }
            if (!parse_u64(value, options.length) || options.length == 0) {
                error = "invalid --length value";
                return false;
            }
            options.have_length = true;
            continue;
        }
        if (arg == L"--fs") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--fs")) {
                return false;
            }
            const std::string fs = utf::narrow(value);
            if (fs != "auto" && fs != "ntfs" && fs != "fat") {
                error = "--fs must be auto, ntfs, or fat";
                return false;
            }
            options.fs = fs;
            continue;
        }
        if (arg == L"--output" || arg == L"-o") {
            if (!require_value(argc, argv, i, options.output, error, "--output")) {
                return false;
            }
            have_output = true;
            continue;
        }
        if (arg == L"--report") {
            if (!require_value(argc, argv, i, options.report, error, "--report")) {
                return false;
            }
            continue;
        }
        if (arg == L"--max-records") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--max-records")) {
                return false;
            }
            if (!parse_u64(value, options.max_records)) {
                error = "invalid --max-records value";
                return false;
            }
            continue;
        }
        if (arg == L"--max-files") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--max-files")) {
                return false;
            }
            uint64_t number = 0;
            if (!parse_u64(value, number) || number > 1000000) {
                error = "invalid --max-files value";
                return false;
            }
            options.max_files = static_cast<size_t>(number);
            continue;
        }
        if (arg == L"--max-file-size") {
            std::wstring value;
            if (!require_value(argc, argv, i, value, error, "--max-file-size")) {
                return false;
            }
            if (!parse_u64(value, options.max_file_size) ||
                options.max_file_size == 0) {
                error = "invalid --max-file-size value";
                return false;
            }
            continue;
        }
        if (!arg.empty() && arg[0] == L'-') {
            error = "unknown option '" + utf::narrow(arg) + "'";
            return false;
        }

        if (options.source.empty()) {
            options.source = arg;
        } else if (positional_output_allowed && !have_output && options.output.empty()) {
            options.output = arg;
            have_output = true;
        } else {
            error = "unexpected extra argument '" + utf::narrow(arg) + "'";
            return false;
        }
    }

    if (options.source.empty()) {
        error = "missing source path";
        return false;
    }
    if (options.partition != 0 && options.have_offset) {
        error = "--partition and --offset cannot be combined";
        return false;
    }
    if (options.whole && (options.partition != 0 || options.have_offset)) {
        error = "--whole cannot be combined with --partition or --offset";
        return false;
    }
    if ((options.command == "recover" || options.command == "carve") &&
        options.output.empty()) {
        error = options.command + " requires --output <directory>";
        return false;
    }
    if (options.command == "info" && !options.report.empty()) {
        error = "--report is only valid for scan, recover, and carve";
        return false;
    }
    if (options.command == "info" && !options.output.empty()) {
        error = "--output is not valid for info";
        return false;
    }

    return true;
}

}  // namespace diskreco::cli
