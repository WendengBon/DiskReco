// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "recovery/path_safety.h"

#include <cwctype>

namespace diskreco::recovery {
namespace {

constexpr wchar_t kReplacement = L'_';
constexpr size_t kMaxComponent = 100;

bool is_reserved_device_name(const std::wstring& name) {
    std::wstring base = name;
    const size_t dot = base.find(L'.');
    if (dot != std::wstring::npos) {
        base.resize(dot);
    }
    while (!base.empty() && base.back() == L' ') {
        base.pop_back();
    }
    for (wchar_t& c : base) {
        c = static_cast<wchar_t>(::towupper(c));
    }
    if (base == L"CON" || base == L"PRN" || base == L"AUX" || base == L"NUL") {
        return true;
    }
    if (base.size() == 4 &&
        (base.compare(0, 3, L"COM") == 0 || base.compare(0, 3, L"LPT") == 0) &&
        base[3] >= L'1' && base[3] <= L'9') {
        return true;
    }
    return false;
}

bool is_invalid_character(wchar_t c) {
    if (c < 0x20 || c == 0x7F) {
        return true;
    }
    switch (c) {
        case L'<':
        case L'>':
        case L':':
        case L'"':
        case L'/':
        case L'\\':
        case L'|':
        case L'?':
        case L'*':
            return true;
        default:
            return false;
    }
}

}  // namespace

std::wstring sanitize_component(const std::wstring& component) {
    std::wstring out;
    out.reserve(component.size());
    for (wchar_t c : component) {
        out.push_back(is_invalid_character(c) ? kReplacement : c);
    }
    while (!out.empty() && (out.back() == L'.' || out.back() == L' ')) {
        out.pop_back();
    }
    if (out.empty() || out == L"." || out == L"..") {
        out = L"_";
    }
    if (is_reserved_device_name(out)) {
        out = L"_" + out;
    }
    if (out.size() > kMaxComponent) {
        out.resize(kMaxComponent);
        while (!out.empty() && (out.back() == L'.' || out.back() == L' ')) {
            out.pop_back();
        }
        if (out.empty()) {
            out = L"_";
        }
    }
    return out;
}

std::vector<std::wstring> split_relative_path(const std::wstring& relative_path) {
    std::vector<std::wstring> parts;
    std::wstring current;
    for (wchar_t c : relative_path) {
        if (c == L'\\' || c == L'/') {
            if (!current.empty()) {
                parts.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        parts.push_back(current);
    }
    return parts;
}

std::wstring sanitize_relative_path(const std::wstring& volume_path) {
    std::wstring out;
    for (const std::wstring& raw : split_relative_path(volume_path)) {
        if (raw == L"." || raw == L"..") {
            continue;
        }
        const std::wstring component = sanitize_component(raw);
        if (component.empty()) {
            continue;
        }
        if (!out.empty()) {
            out.push_back(L'\\');
        }
        out += component;
    }
    if (out.empty()) {
        out = L"recovered_file";
    }
    return out;
}

bool is_safe_relative_path(const std::wstring& candidate) {
    if (candidate.empty()) {
        return false;
    }
    if (candidate[0] == L'\\' || candidate[0] == L'/' ||
        (candidate.size() >= 2 && candidate[1] == L':')) {
        return false;
    }
    for (const std::wstring& part : split_relative_path(candidate)) {
        if (part == L"." || part == L"..") {
            return false;
        }
    }
    return true;
}

std::wstring limit_path_length(const std::wstring& relative_path,
                               size_t maximum_total, size_t root_length) {
    if (maximum_total <= root_length + 2) {
        return L"recovered_file";
    }
    const size_t budget = maximum_total - root_length - 1;
    std::vector<std::wstring> parts = split_relative_path(relative_path);
    if (parts.empty()) {
        return L"recovered_file";
    }
    if (parts.size() == 1 && parts[0].size() <= budget) {
        return parts[0];
    }

    // Keep the leaf name: it carries the extension and is the most useful part
    // of the path.  Shorten parent components to fit the remaining budget.
    std::wstring leaf = parts.back();
    if (leaf.size() > budget - 1) {
        leaf.resize(budget - 1);
    }
    const size_t leaf_separator = parts.size() > 1 ? 1 : 0;
    const size_t parents_budget =
        budget > leaf.size() + leaf_separator
            ? budget - leaf.size() - leaf_separator
            : 0;

    std::wstring parents;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        std::wstring part = parts[i];
        const size_t separator = parents.empty() ? 0 : 1;
        if (parents.size() + separator + part.size() > parents_budget) {
            const size_t available = parents_budget > parents.size() + separator
                                         ? parents_budget - parents.size() - separator
                                         : 0;
            if (available < 4) {
                break;
            }
            part.resize(available);
        }
        if (!parents.empty()) {
            parents.push_back(L'\\');
        }
        parents += part;
    }

    std::wstring out = parents.empty() ? leaf : parents + L"\\" + leaf;
    if (out.size() > budget) {
        out.resize(budget);
    }
    return out.empty() ? L"recovered_file" : out;
}

}  // namespace diskreco::recovery
