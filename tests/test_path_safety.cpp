// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include "recovery/path_safety.h"

using namespace diskreco;

TEST(path_sanitize_component) {
    CHECK_EQ(recovery::sanitize_component(L"normal.txt"), std::wstring(L"normal.txt"));
    CHECK_EQ(recovery::sanitize_component(L"a<b>c:d\"e/f\\g|h?i*j"),
             std::wstring(L"a_b_c_d_e_f_g_h_i_j"));
    CHECK_EQ(recovery::sanitize_component(L".."), std::wstring(L"_"));
    CHECK_EQ(recovery::sanitize_component(L"CON"), std::wstring(L"_CON"));
    CHECK_EQ(recovery::sanitize_component(L"com1.txt"), std::wstring(L"_com1.txt"));
    CHECK_EQ(recovery::sanitize_component(L"trailing...   "),
             std::wstring(L"trailing"));
    CHECK_EQ(recovery::sanitize_component(L"\x01" L"control"),
             std::wstring(L"_control"));
}

TEST(path_sanitize_relative_rejects_traversal) {
    CHECK_EQ(recovery::sanitize_relative_path(L"\\Users\\..\\evil\\file.txt"),
             std::wstring(L"Users\\evil\\file.txt"));
    CHECK_EQ(recovery::sanitize_relative_path(L"..\\..\\file.txt"),
             std::wstring(L"file.txt"));
    CHECK_EQ(recovery::sanitize_relative_path(L"\\"), std::wstring(L"recovered_file"));
    CHECK(!recovery::is_safe_relative_path(L"..\\file.txt"));
    CHECK(!recovery::is_safe_relative_path(L"C:\\Windows\\file.txt"));
    CHECK(!recovery::is_safe_relative_path(L"\\absolute"));
    CHECK(recovery::is_safe_relative_path(L"Users\\file.txt"));
}

TEST(path_length_limit_preserves_leaf) {
    std::wstring relative = L"directory\\";
    relative += std::wstring(200, L'a');
    relative += L"\\file.txt";
    const std::wstring limited = recovery::limit_path_length(relative, 120, 20);
    CHECK(limited.size() + 20 < 120);
    CHECK(limited.find(L"file.txt") != std::wstring::npos);
    CHECK(recovery::is_safe_relative_path(limited));
}
