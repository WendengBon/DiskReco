// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors
//
// Minimal test harness.  No external test framework: the XP toolchain is old
// enough that fewer moving parts is a feature.

#pragma once

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace diskreco::test {

struct Case {
    const char* name;
    void (*function)();
};

std::vector<Case>& registry();

struct Registrar {
    Registrar(const char* name, void (*function)()) {
        registry().push_back(Case{name, function});
    }
};

class Failure : public std::runtime_error {
public:
    Failure(const std::string& message, const char* file, int line)
        : std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " +
                             message) {}
};

int run_all();

}  // namespace diskreco::test

#define TEST(name)                                                           \
    static void name();                                                      \
    static ::diskreco::test::Registrar registrar_##name(#name, &name);       \
    static void name()

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            throw ::diskreco::test::Failure("CHECK failed: " #condition,     \
                                            __FILE__, __LINE__);             \
        }                                                                    \
    } while (false)

#define CHECK_EQ(actual, expected)                                           \
    do {                                                                     \
        if (!((actual) == (expected))) {                                     \
            throw ::diskreco::test::Failure(                                 \
                std::string("CHECK_EQ failed: " #actual " == " #expected),   \
                __FILE__, __LINE__);                                         \
        }                                                                    \
    } while (false)
