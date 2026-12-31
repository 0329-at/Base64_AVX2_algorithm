// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Entry point and runner for the zero-dependency Base64 test suite.
// Usage: base64_avx2_tests [--list] [--filter=substring | substring]

#include "support/test_framework.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>
#include <tuple>

namespace {

void print_usage(const char* program) {
    std::cout << "usage: " << program << " [--list] [--filter=substring | substring]\n";
}

} // namespace

int main(int argc, char** argv) {
    using namespace testfw;
    std::string filter;
    bool list_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--list") {
            list_only = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg.rfind("--filter=", 0) == 0) {
            filter = std::string(arg.substr(9));
        } else if (!arg.empty() && arg[0] != '-') {
            filter = std::string(arg);
        } else {
            std::cerr << "unknown argument: " << arg << "\n";
            print_usage(argv[0]);
            return 2;
        }
    }

    std::vector<TestCase>& tests = registry();
    std::sort(tests.begin(), tests.end(), [](const TestCase& lhs, const TestCase& rhs) {
        return std::tie(lhs.suite, lhs.name) < std::tie(rhs.suite, rhs.name);
    });

    if (list_only) {
        for (const TestCase& test : tests) {
            std::cout << test.suite << "." << test.name << "\n";
        }
        return 0;
    }

    int selected = 0;
    int passed = 0;
    int failed = 0;
    for (const TestCase& test : tests) {
        const std::string full = test.suite + "." + test.name;
        if (!filter.empty() && full.find(filter) == std::string::npos) continue;
        ++selected;
        current_test() = full;
        const int failures_before = total_failures();
        try {
            test.function();
        } catch (const AbortTest&) {
            // A REQUIRE_* failure was already recorded with its location.
        } catch (const std::exception& error) {
            print_failure("<uncaught>", 0,
                          "unhandled std::exception in " + full + ": " + error.what());
        } catch (...) {
            print_failure("<uncaught>", 0, "unhandled non-std exception in " + full);
        }
        if (total_failures() == failures_before) {
            ++passed;
        } else {
            ++failed;
            std::cout << "FAILED " << full << "\n";
        }
    }
    current_test().clear();

    std::cout << "\n[==========] " << selected << " tests selected of " << tests.size()
              << " registered; " << passed << " passed, " << failed << " failed; " << total_checks()
              << " checks\n";
    if (selected == 0) {
        std::cerr << "no tests matched filter: " << filter << "\n";
        return 2;
    }
    return failed == 0 ? 0 : 1;
}
