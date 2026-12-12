// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Path sanitisation for recovered data.  Filesystem names are untrusted input:
// they may contain path separators, "..", control characters, reserved device
// names, or be far longer than MAX_PATH.  Nothing derived from metadata is ever
// used as an absolute path or allowed to escape the output directory.

#pragma once

#include <string>
#include <vector>

namespace diskreco::recovery {

std::wstring sanitize_component(const std::wstring& component);

// Converts a volume-style path ("\Users\...\name.txt") into a safe, relative
// path below the output root.  Never returns an absolute path and never contains
// "." or ".." components.
std::wstring sanitize_relative_path(const std::wstring& volume_path);

std::vector<std::wstring> split_relative_path(const std::wstring& relative_path);

// True when `candidate` is a normalized, relative path with no traversal.
bool is_safe_relative_path(const std::wstring& candidate);

// Shortens a relative path so that root + relative stays below MAX_PATH.
std::wstring limit_path_length(const std::wstring& relative_path,
                               size_t maximum_total, size_t root_length);

}  // namespace diskreco::recovery
