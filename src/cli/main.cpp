// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "cli/args.h"
#include "cli/commands.h"
#include "platform/console.h"
#include "platform/utf.h"

#include <cstdio>

int wmain(int argc, wchar_t** argv) {
    diskreco::cli::Options options;
    std::string error;
    if (!diskreco::cli::parse_command_line(argc, argv, options, error)) {
        diskreco::console::write_err_utf8("error: " + error + "\n\n");
        diskreco::console::write_err_utf8(diskreco::cli::usage_text());
        return 2;
    }
    if (options.help) {
        diskreco::console::write_out_utf8(diskreco::cli::usage_text());
        // A double-clicked console program otherwise exits before the window's
        // text can be read.  Pause only for a no-argument interactive launch;
        // scripted and CI invocations always pass arguments and stay non-blocking.
        if (argc <= 1 && diskreco::console::stdout_is_console()) {
            diskreco::console::write_out_utf8("\nPress Enter to exit...\n");
            std::getchar();
        }
        return 0;
    }
    if (options.version) {
        diskreco::console::write_out_utf8(diskreco::cli::version_text());
        return 0;
    }
    return diskreco::cli::run(options);
}
