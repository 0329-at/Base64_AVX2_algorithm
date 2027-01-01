// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#pragma once

// Zero-dependency test framework for the Base64 library test suite.
// Registration happens through static constructors in every test translation
// unit; test_main.cpp owns the entry point and the runner.

#include <base64_avx2.hpp>

#include <cstddef>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace testfw {

struct TestCase {
    std::string suite;
    std::string name;
    void (*function)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& total_checks() {
    static int value = 0;
    return value;
}

inline int& total_failures() {
    static int value = 0;
    return value;
}

inline std::string& current_test() {
    static std::string value;
    return value;
}

struct Registrar {
    Registrar(const char* suite, const char* name, void (*function)()) {
        registry().push_back(TestCase{suite, name, function});
    }
};

// Thrown by the REQUIRE_* macros to abandon the current test immediately.
struct AbortTest {};

inline const char* error_code_name(base64_avx2::ErrorCode code) {
    switch (code) {
    case base64_avx2::ErrorCode::Ok: return "Ok";
    case base64_avx2::ErrorCode::InvalidLength: return "InvalidLength";
    case base64_avx2::ErrorCode::InvalidCharacter: return "InvalidCharacter";
    case base64_avx2::ErrorCode::InvalidPadding: return "InvalidPadding";
    case base64_avx2::ErrorCode::NonCanonical: return "NonCanonical";
    case base64_avx2::ErrorCode::OutputTooSmall: return "OutputTooSmall";
    case base64_avx2::ErrorCode::InvalidAlphabet: return "InvalidAlphabet";
    }
    return "Unknown";
}

inline std::string index_text(std::size_t index) {
    if (index == base64_avx2::npos) return "npos";
    return std::to_string(index);
}

// Printable, escaped representation of a byte string, truncated for very long
// inputs. Every failure message uses this so embedded NULs and high bytes are
// never silently swallowed by the terminal or a string comparison.
inline std::string describe(std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    const std::size_t limit = value.size() > 160 ? 160 : value.size();
    std::string out;
    out.reserve(limit + 24);
    out.push_back('"');
    for (std::size_t i = 0; i < limit; ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\0': out += "\\0"; break;
        default:
            if (c >= 0x20 && c < 0x7F) {
                out.push_back(static_cast<char>(c));
            } else {
                out += "\\x";
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0x0F]);
            }
            break;
        }
    }
    if (value.size() > limit) out += "...";
    out.push_back('"');
    out += " (len=" + std::to_string(value.size()) + ")";
    return out;
}

inline std::string format_value(std::string_view value) { return describe(value); }
inline std::string format_value(const std::string& value) { return describe(value); }
inline std::string format_value(const char* value) {
    return describe(std::string_view(value == nullptr ? "" : value));
}
template <typename T>
inline std::string format_value(const T& value) {
    std::ostringstream oss;
    oss << value;
    return oss.str();
}

inline void print_failure(const char* file, int line, const std::string& message) {
    ++total_failures();
    std::cerr << "  FAIL [" << current_test() << "] " << file << ":" << line << "\n"
              << "    " << message << "\n";
}

// Lightweight assertion handle. The destructor records a failure; operator<<
// appends context only when the check failed.
class CheckResult {
public:
    CheckResult(bool passed, const char* file, int line, std::string message)
        : passed_(passed), file_(file), line_(line), message_(std::move(message)) {
        ++total_checks();
    }
    CheckResult(const CheckResult&) = delete;
    CheckResult& operator=(const CheckResult&) = delete;
    CheckResult(CheckResult&&) = delete;
    CheckResult& operator=(CheckResult&&) = delete;
    ~CheckResult() {
        if (!passed_) print_failure(file_, line_, message_);
    }
    template <typename T>
    CheckResult& operator<<(const T& value) {
        if (!passed_) {
            std::ostringstream oss;
            oss << value;
            message_ += oss.str();
        }
        return *this;
    }

private:
    bool passed_;
    const char* file_;
    int line_;
    std::string message_;
};

template <typename A, typename B>
inline CheckResult make_eq_check(const A& actual, const B& expected, const char* actual_expr,
                                 const char* expected_expr, const char* file, int line) {
    const bool passed = (actual == expected);
    std::string message;
    if (!passed) {
        std::ostringstream oss;
        oss << "EXPECT_EQ(" << actual_expr << ", " << expected_expr << ") failed\n"
            << "    actual:   " << format_value(actual) << "\n"
            << "    expected: " << format_value(expected);
        message = oss.str();
    }
    return CheckResult(passed, file, line, std::move(message));
}

template <typename A, typename B, typename Relation>
inline CheckResult make_cmp_check(const A& actual, const B& expected, Relation relation,
                                  const char* actual_expr, const char* expected_expr,
                                  const char* relation_name, const char* file, int line) {
    const bool passed = relation(actual, expected);
    std::string message;
    if (!passed) {
        std::ostringstream oss;
        oss << "EXPECT_" << relation_name << "(" << actual_expr << ", " << expected_expr
            << ") failed\n"
            << "    actual:   " << format_value(actual) << "\n"
            << "    expected: " << format_value(expected) << " (" << relation_name << ")";
        message = oss.str();
    }
    return CheckResult(passed, file, line, std::move(message));
}

inline CheckResult make_contains_check(std::string_view haystack, std::string_view needle,
                                       const char* haystack_expr, const char* needle_expr,
                                       bool expect_present, const char* file, int line) {
    const bool found = haystack.find(needle) != std::string_view::npos;
    const bool passed = (found == expect_present);
    std::string message;
    if (!passed) {
        std::ostringstream oss;
        oss << "EXPECT_" << (expect_present ? "CONTAINS" : "NOT_CONTAINS") << "(" << haystack_expr
            << ", " << needle_expr << ") failed\n"
            << "    haystack: " << describe(haystack) << "\n"
            << "    needle:   " << describe(needle);
        message = oss.str();
    }
    return CheckResult(passed, file, line, std::move(message));
}

// Captures everything an exception-based check needs without letting a wrong
// exception type escape into the runner as an unhandled exception.
struct ErrorReport {
    bool threw = false;
    bool is_base64_error = false;
    bool is_invalid_argument = false;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::string message;
};

template <typename Fn>
inline ErrorReport capture_error(Fn&& fn) {
    ErrorReport report;
    try {
        fn();
    } catch (const base64_avx2::Error& error) {
        report.threw = true;
        report.is_base64_error = true;
        report.is_invalid_argument = true;
        report.code = error.code();
        report.index = error.index();
        report.message = error.what();
    } catch (const std::invalid_argument& error) {
        report.threw = true;
        report.is_invalid_argument = true;
        report.message = error.what();
    } catch (const std::exception& error) {
        report.threw = true;
        report.message = std::string("non-invalid_argument std::exception: ") + error.what();
    } catch (...) {
        report.threw = true;
        report.message = "non-std exception";
    }
    return report;
}

inline CheckResult make_error_check(const ErrorReport& report, base64_avx2::ErrorCode expected_code,
                                    std::size_t expected_index, const char* expr, const char* file,
                                    int line) {
    if (!report.threw) {
        std::ostringstream oss;
        oss << "EXPECT_ERROR(" << expr << "): expected Error(" << error_code_name(expected_code)
            << ", " << index_text(expected_index) << ") but nothing was thrown";
        return CheckResult(false, file, line, oss.str());
    }
    if (!report.is_base64_error) {
        std::ostringstream oss;
        oss << "EXPECT_ERROR(" << expr << "): expected base64_avx2::Error but caught: " << report.message;
        return CheckResult(false, file, line, oss.str());
    }
    if (report.code != expected_code || report.index != expected_index) {
        std::ostringstream oss;
        oss << "EXPECT_ERROR(" << expr << "): expected Error(" << error_code_name(expected_code)
            << ", " << index_text(expected_index) << ") but got Error(" << error_code_name(report.code)
            << ", " << index_text(report.index) << "); what() = " << describe(report.message);
        return CheckResult(false, file, line, oss.str());
    }
    if (report.code == base64_avx2::ErrorCode::Ok) {
        std::ostringstream oss;
        oss << "EXPECT_ERROR(" << expr << "): an Error must never carry ErrorCode::Ok";
        return CheckResult(false, file, line, oss.str());
    }
    if (report.message.empty()) {
        std::ostringstream oss;
        oss << "EXPECT_ERROR(" << expr << "): Error::what() must not be empty";
        return CheckResult(false, file, line, oss.str());
    }
    return CheckResult(true, file, line, std::string());
}

inline CheckResult make_no_throw_check(const ErrorReport& report, const char* expr, const char* file,
                                       int line) {
    if (!report.threw) return CheckResult(true, file, line, std::string());
    std::ostringstream oss;
    oss << "EXPECT_NO_THROW(" << expr << "): threw " << report.message;
    return CheckResult(false, file, line, oss.str());
}

template <typename Exception, typename Fn>
inline CheckResult make_throw_check(Fn&& fn, const char* expr, const char* type_name,
                                    const char* file, int line) {
    try {
        fn();
    } catch (const Exception&) {
        return CheckResult(true, file, line, std::string());
    } catch (const std::exception& error) {
        std::ostringstream oss;
        oss << "EXPECT_THROW_AS(" << expr << ", " << type_name
            << "): threw a different std::exception: " << error.what();
        return CheckResult(false, file, line, oss.str());
    } catch (...) {
        std::ostringstream oss;
        oss << "EXPECT_THROW_AS(" << expr << ", " << type_name << "): threw a non-std exception";
        return CheckResult(false, file, line, oss.str());
    }
    std::ostringstream oss;
    oss << "EXPECT_THROW_AS(" << expr << ", " << type_name << "): nothing was thrown";
    return CheckResult(false, file, line, oss.str());
}

[[noreturn]] inline void throw_require_failure(const std::string& message, const char* file,
                                               int line) {
    ++total_checks();
    print_failure(file, line, message);
    throw AbortTest{};
}

} // namespace testfw

#define TEST(suite, name)                                                                         \
    static void testfw_function_##suite##_##name();                                                \
    static const ::testfw::Registrar testfw_registrar_##suite##_##name(                            \
        #suite, #name, &testfw_function_##suite##_##name);                                         \
    static void testfw_function_##suite##_##name()

#define REQUIRE(condition)                                                                        \
    do {                                                                                          \
        if (condition) {                                                                          \
            ++::testfw::total_checks();                                                           \
        } else {                                                                                  \
            ::testfw::throw_require_failure(std::string("REQUIRE(" #condition ") failed"),       \
                                             __FILE__, __LINE__);                                 \
        }                                                                                         \
    } while (false)

#define REQUIRE_EQ(actual, expected)                                                              \
    do {                                                                                          \
        const auto& testfw_actual = (actual);                                                     \
        const auto& testfw_expected = (expected);                                                 \
        if (testfw_actual == testfw_expected) {                                                   \
            ++::testfw::total_checks();                                                           \
        } else {                                                                                  \
            ::testfw::throw_require_failure(                                                      \
                std::string("REQUIRE_EQ(" #actual ", " #expected ") failed\n    actual:   ") +    \
                    ::testfw::format_value(testfw_actual) + "\n    expected: " +                  \
                    ::testfw::format_value(testfw_expected),                                     \
                __FILE__, __LINE__);                                                              \
        }                                                                                         \
    } while (false)

#define EXPECT_TRUE(condition)                                                                    \
    ::testfw::CheckResult(static_cast<bool>(condition), __FILE__, __LINE__,                        \
                          std::string("EXPECT_TRUE(" #condition ") failed"))

#define EXPECT_FALSE(condition)                                                                   \
    ::testfw::CheckResult(!static_cast<bool>(condition), __FILE__, __LINE__,                       \
                          std::string("EXPECT_FALSE(" #condition ") failed"))

#define EXPECT_EQ(actual, expected)                                                               \
    ::testfw::make_eq_check((actual), (expected), #actual, #expected, __FILE__, __LINE__)

#define EXPECT_NE(actual, expected)                                                               \
    ::testfw::make_cmp_check((actual), (expected), std::not_equal_to<>{}, #actual, #expected,      \
                             "NE", __FILE__, __LINE__)

#define EXPECT_LT(actual, expected)                                                               \
    ::testfw::make_cmp_check((actual), (expected), std::less<>{}, #actual, #expected, "LT",        \
                             __FILE__, __LINE__)

#define EXPECT_LE(actual, expected)                                                               \
    ::testfw::make_cmp_check((actual), (expected), std::less_equal<>{}, #actual, #expected, "LE",  \
                             __FILE__, __LINE__)

#define EXPECT_GT(actual, expected)                                                               \
    ::testfw::make_cmp_check((actual), (expected), std::greater<>{}, #actual, #expected, "GT",     \
                             __FILE__, __LINE__)

#define EXPECT_GE(actual, expected)                                                               \
    ::testfw::make_cmp_check((actual), (expected), std::greater_equal<>{}, #actual, #expected,     \
                             "GE", __FILE__, __LINE__)

#define EXPECT_CONTAINS(haystack, needle)                                                         \
    ::testfw::make_contains_check((haystack), (needle), #haystack, #needle, true, __FILE__,       \
                                  __LINE__)

#define EXPECT_NOT_CONTAINS(haystack, needle)                                                     \
    ::testfw::make_contains_check((haystack), (needle), #haystack, #needle, false, __FILE__,      \
                                  __LINE__)

#define EXPECT_ERROR(expr, expected_code, expected_index)                                         \
    ::testfw::make_error_check(::testfw::capture_error([&]() { expr; }), (expected_code),  \
                               (expected_index), #expr, __FILE__, __LINE__)

#define EXPECT_NO_THROW(expr)                                                                     \
    ::testfw::make_no_throw_check(::testfw::capture_error([&]() { expr; }), #expr,         \
                                  __FILE__, __LINE__)

#define EXPECT_THROW_AS(expr, ExceptionType)                                                      \
    ::testfw::make_throw_check<ExceptionType>([&]() { expr; }, #expr, #ExceptionType,      \
                                              __FILE__, __LINE__)
