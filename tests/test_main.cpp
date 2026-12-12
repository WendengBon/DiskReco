// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 DiskReco contributors

#include "test_framework.h"

#include <exception>

namespace diskreco::test {

std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

int run_all() {
    unsigned failures = 0;
    for (const Case& test : registry()) {
        try {
            test.function();
            std::printf("[ PASS ] %s\n", test.name);
        } catch (const std::exception& exception) {
            std::printf("[ FAIL ] %s\n         %s\n", test.name, exception.what());
            ++failures;
        } catch (...) {
            std::printf("[ FAIL ] %s\n         unknown exception\n", test.name);
            ++failures;
        }
    }
    std::printf("\n%u test(s), %u failure(s)\n",
                static_cast<unsigned>(registry().size()), failures);
    return failures == 0 ? 0 : 1;
}

}  // namespace diskreco::test

int main() {
    return diskreco::test::run_all();
}
