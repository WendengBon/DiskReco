// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Console output helper.  Windows XP's console does not reliably render UTF-8,
// so interactive output goes through WriteConsoleW; redirected output is UTF-8.

#pragma once

#include <string>

namespace diskreco::console {

bool stdout_is_console();
bool stderr_is_console();

void write_out(const std::wstring& text);
void write_err(const std::wstring& text);
void write_out_utf8(const std::string& text);
void write_err_utf8(const std::string& text);

}  // namespace diskreco::console
