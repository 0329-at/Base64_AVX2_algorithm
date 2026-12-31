// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#pragma once

// Shared assertion helpers used by the test translation units. Every helper
// evaluates the library and the independent reference (or explicit
// expectations) and reports failures at the caller's file/line.

#include "ref_base64.hpp"
#include "test_framework.hpp"

#include <base64_avx2.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace testhelp {

inline std::string_view alphabet_name(base64_avx2::Alphabet alphabet) {
    return alphabet == base64_avx2::Alphabet::Standard ? "standard" : "urlsafe";
}

inline std::string_view padding_name(base64_avx2::DecodePadding padding) {
    switch (padding) {
    case base64_avx2::DecodePadding::Required: return "Required";
    case base64_avx2::DecodePadding::Optional: return "Optional";
    case base64_avx2::DecodePadding::Omitted: return "Omitted";
    }
    return "Unknown";
}

inline std::string encode_context(base64_avx2::Alphabet alphabet, bool padded) {
    std::string text = "alphabet=";
    text += alphabet_name(alphabet);
    text += ", padded=";
    text += padded ? "true" : "false";
    return text;
}

inline std::string decode_context(base64_avx2::Alphabet alphabet, base64_avx2::DecodePadding padding,
                                  bool canonical) {
    std::string text = "alphabet=";
    text += alphabet_name(alphabet);
    text += ", padding=";
    text += padding_name(padding);
    text += ", canonical=";
    text += canonical ? "true" : "false";
    return text;
}

inline std::vector<base64_avx2::Alphabet> all_alphabets() {
    return {base64_avx2::Alphabet::Standard, base64_avx2::Alphabet::UrlSafe};
}

inline std::vector<base64_avx2::DecodePadding> all_paddings() {
    return {base64_avx2::DecodePadding::Required, base64_avx2::DecodePadding::Optional,
            base64_avx2::DecodePadding::Omitted};
}

struct EncodeVariation {
    base64_avx2::Alphabet alphabet;
    bool padded;
};

struct DecodeVariation {
    base64_avx2::Alphabet alphabet;
    base64_avx2::DecodePadding padding;
    bool canonical;
};

inline std::vector<EncodeVariation> all_encode_variations() {
    std::vector<EncodeVariation> variations;
    for (const base64_avx2::Alphabet alphabet : all_alphabets()) {
        for (const bool padded : {true, false}) variations.push_back({alphabet, padded});
    }
    return variations;
}

inline std::vector<DecodeVariation> all_decode_variations() {
    std::vector<DecodeVariation> variations;
    for (const base64_avx2::Alphabet alphabet : all_alphabets()) {
        for (const base64_avx2::DecodePadding padding : all_paddings()) {
            for (const bool canonical : {true, false}) variations.push_back({alphabet, padding, canonical});
        }
    }
    return variations;
}

inline std::string bytes(std::initializer_list<int> values) {
    std::string out;
    out.reserve(values.size());
    for (const int value : values) {
        out.push_back(static_cast<char>(static_cast<unsigned char>(value & 0xFF)));
    }
    return out;
}

// Deterministic xorshift32 byte pattern; no external state or files.
inline std::string pattern_bytes(std::size_t size, std::uint32_t seed = 0x12345678u) {
    std::uint32_t state = seed != 0 ? seed : 0x9E3779B9u;
    std::string out(size, '\0');
    for (std::size_t i = 0; i < size; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        out[i] = static_cast<char>((state >> 16) & 0xFFu);
    }
    return out;
}

inline std::string repeat(std::string_view unit, std::size_t total) {
    std::string out;
    out.reserve(total);
    while (out.size() < total) {
        const std::size_t take = std::min(unit.size(), total - out.size());
        out.append(unit.data(), take);
    }
    return out;
}

struct DecodeCall {
    bool threw = false;
    bool is_base64_error = false;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::string message;
    std::string value;
};

inline DecodeCall call_decode(std::string_view input, const base64_avx2::DecodeOptions& options) {
    DecodeCall call;
    try {
        call.value = base64_avx2::decode(input, options);
    } catch (const base64_avx2::Error& error) {
        call.threw = true;
        call.is_base64_error = true;
        call.code = error.code();
        call.index = error.index();
        call.message = error.what();
    } catch (const std::exception& error) {
        call.threw = true;
        call.message = std::string("unexpected std::exception: ") + error.what();
    } catch (...) {
        call.threw = true;
        call.message = "unexpected non-std exception";
    }
    return call;
}

struct DecodeIntoCall {
    bool threw = false;
    bool is_base64_error = false;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::size_t written = 0;
    std::string message;
    std::string buffer;
};

inline DecodeIntoCall call_decode_into(std::string_view input,
                                       const base64_avx2::DecodeOptions& options, std::size_t capacity,
                                       char fill) {
    DecodeIntoCall call;
    call.buffer.assign(capacity, fill);
    try {
        call.written = base64_avx2::decode_into(
            std::span<char>(call.buffer.data(), call.buffer.size()), input, options);
    } catch (const base64_avx2::Error& error) {
        call.threw = true;
        call.is_base64_error = true;
        call.code = error.code();
        call.index = error.index();
        call.message = error.what();
    } catch (const std::exception& error) {
        call.threw = true;
        call.message = std::string("unexpected std::exception: ") + error.what();
    } catch (...) {
        call.threw = true;
        call.message = "unexpected non-std exception";
    }
    return call;
}

template <typename A, typename B>
inline void expect_eq_at(const A& actual, const B& expected, std::string_view actual_expr,
                         std::string_view expected_expr, const char* file, int line,
                         std::string_view context) {
    const bool passed = (actual == expected);
    std::string message;
    if (!passed) {
        std::ostringstream oss;
        oss << "EXPECT_EQ(" << actual_expr << ", " << expected_expr << ") failed\n"
            << "    actual:   " << testfw::format_value(actual) << "\n"
            << "    expected: " << testfw::format_value(expected);
        if (!context.empty()) oss << "\n    context:  " << context;
        message = oss.str();
    }
    testfw::CheckResult(passed, file, line, std::move(message));
}

inline void expect_true_at(bool value, std::string_view expr, const char* file, int line,
                           std::string_view context) {
    std::string message;
    if (!value) {
        std::ostringstream oss;
        oss << "EXPECT_TRUE(" << expr << ") failed";
        if (!context.empty()) oss << "\n    context:  " << context;
        message = oss.str();
    }
    testfw::CheckResult(value, file, line, std::move(message));
}

// Differential encode check: compare encode()/encode_into() with the reference
// for exact capacity, extra capacity and too-small buffers.
inline void check_encode_variation(std::string_view input, base64_avx2::Alphabet alphabet, bool padded,
                                   const char* file, int line, std::string_view label = {}) {
    const base64_avx2::EncodeOptions options{alphabet, padded};
    const std::string expected = ref::encode(input, alphabet, padded);
    std::string ctx = encode_context(alphabet, padded);
    if (!label.empty()) {
        ctx += " ";
        ctx += label;
    }
    ctx += " input=";
    ctx += testfw::describe(input);

    expect_eq_at(base64_avx2::encoded_size(input.size(), padded), expected.size(),
                 "encoded_size(input.size(), padded)", "reference encoded length", file, line, ctx);
    expect_eq_at(base64_avx2::encode(input, options), expected, "encode(input, options)",
                 "reference.encode", file, line, ctx);

    // Exact capacity as a subspan of a larger guarded backing buffer.
    {
        constexpr char guard = '\x7E';
        const std::size_t offset = 3;
        std::string backing(expected.size() + offset + 11, guard);
        std::size_t written = 0;
        bool threw = false;
        try {
            written = base64_avx2::encode_into(std::span<char>(backing.data() + offset, expected.size()),
                                          input, options);
        } catch (...) {
            threw = true;
        }
        expect_eq_at(threw, false, "encode_into(exact) throws", "false", file, line, ctx);
        if (!threw) {
            expect_eq_at(written, expected.size(), "encode_into(exact) return",
                         "reference encoded length", file, line, ctx);
            expect_eq_at(backing.substr(offset, expected.size()), expected,
                         "encode_into(exact) span content", "reference.encode", file, line, ctx);
            expect_eq_at(backing.substr(0, offset), std::string(offset, guard),
                         "encode_into(exact) prefix guards", "untouched", file, line, ctx);
            expect_eq_at(backing.substr(offset + expected.size()), std::string(11, guard),
                         "encode_into(exact) suffix guards", "untouched", file, line, ctx);
        }
    }

    // Extra capacity: the tail must stay untouched.
    {
        constexpr char fill = '\xAB';
        std::string buffer(expected.size() + 7, fill);
        std::size_t written = 0;
        bool threw = false;
        try {
            written = base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), input,
                                          options);
        } catch (...) {
            threw = true;
        }
        expect_eq_at(threw, false, "encode_into(extra) throws", "false", file, line, ctx);
        if (!threw) {
            expect_eq_at(written, expected.size(), "encode_into(extra) return",
                         "reference encoded length", file, line, ctx);
            expect_eq_at(buffer.substr(0, expected.size()), expected, "encode_into(extra) prefix",
                         "reference.encode", file, line, ctx);
            expect_eq_at(buffer.substr(expected.size()), std::string(7, fill),
                         "encode_into(extra) tail", "untouched sentinel", file, line, ctx);
        }
    }

    // Too small: OutputTooSmall, npos, message, and nothing written.
    if (!expected.empty()) {
        constexpr char fill = '\x5A';
        for (const std::size_t capacity : {std::size_t{0}, expected.size() - 1}) {
            std::string buffer(capacity, fill);
            const testfw::ErrorReport report = testfw::capture_error([&]() {
                base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), input,
                                          options);
            });
            const std::string cap_text = " (capacity " + std::to_string(capacity) + ")";
            expect_eq_at(report.threw, true, std::string("encode_into(too small) throws") + cap_text,
                         "true", file, line, ctx);
            expect_eq_at(report.is_base64_error, true,
                         std::string("encode_into(too small) throws base64_avx2::Error") + cap_text, "true",
                         file, line, ctx);
            if (report.is_base64_error) {
                expect_eq_at(static_cast<int>(report.code),
                             static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall),
                             std::string("encode_into(too small) Error::code()") + cap_text,
                             "OutputTooSmall", file, line, ctx);
                expect_eq_at(report.index, base64_avx2::npos,
                             std::string("encode_into(too small) Error::index()") + cap_text,
                             "base64_avx2::npos", file, line, ctx);
                expect_true_at(!report.message.empty(),
                               std::string("encode_into(too small) what() non-empty") + cap_text,
                               file, line, ctx);
            }
            expect_eq_at(buffer, std::string(capacity, fill),
                         std::string("encode_into(too small) output untouched") + cap_text,
                         "sentinel buffer", file, line, ctx);
        }
    }
}

// Differential decode check across validate(), decode(), decode_into() (exact,
// oversized, too small and zero capacity) against the reference outcome.
inline void check_decode_variation(std::string_view input, const DecodeVariation& variation,
                                   const char* file, int line, std::string_view label = {}) {
    const base64_avx2::DecodeOptions options{variation.alphabet, variation.padding,
                                        variation.canonical};
    const ref::DecodeOutcome expected =
        ref::decode(input, variation.alphabet, variation.padding, variation.canonical);
    std::string ctx = decode_context(variation.alphabet, variation.padding, variation.canonical);
    if (!label.empty()) {
        ctx += " ";
        ctx += label;
    }
    ctx += " input=";
    ctx += testfw::describe(input);

    expect_eq_at(base64_avx2::validate(input, options), expected.ok, "validate(input, options)",
                 "reference.is_valid", file, line, ctx);

    const DecodeCall call = call_decode(input, options);
    expect_eq_at(call.threw, !expected.ok, "decode(input, options) throws", "reference rejects",
                 file, line, ctx);
    if (expected.ok && !call.threw) {
        expect_eq_at(call.value, expected.output, "decode(input, options)",
                     "reference.output", file, line, ctx);
    } else if (!expected.ok && call.threw) {
        expect_eq_at(call.is_base64_error, true, "decode throws base64_avx2::Error", "true", file,
                     line, ctx);
        if (call.is_base64_error) {
            expect_eq_at(static_cast<int>(call.code), static_cast<int>(expected.code),
                         "decode Error::code()", "reference.code", file, line, ctx);
            expect_eq_at(call.index, expected.index, "decode Error::index()", "reference.index",
                         file, line, ctx);
            expect_true_at(call.code != base64_avx2::ErrorCode::Ok, "decode Error::code() != Ok", file,
                           line, ctx);
            expect_true_at(!call.message.empty(), "decode Error::what() non-empty", file, line, ctx);
        }
    }

    constexpr char fill = '\xCD';
    const std::size_t exact_capacity = expected.output.size();

    // Oversized buffer: exact return value, exact prefix, untouched sentinel tail.
    {
        const std::size_t capacity = exact_capacity + 13;
        const DecodeIntoCall into = call_decode_into(input, options, capacity, fill);
        expect_eq_at(into.threw, !expected.ok, "decode_into(large) throws", "reference rejects",
                     file, line, ctx);
        if (expected.ok && !into.threw) {
            expect_eq_at(into.written, exact_capacity, "decode_into(large) return",
                         "reference.output.size()", file, line, ctx);
            expect_eq_at(into.buffer.substr(0, exact_capacity), expected.output,
                         "decode_into(large) prefix", "reference.output", file, line, ctx);
            expect_eq_at(into.buffer.substr(exact_capacity),
                         std::string(capacity - exact_capacity, fill), "decode_into(large) tail",
                         "untouched sentinel", file, line, ctx);
        } else if (!expected.ok && into.threw) {
            expect_eq_at(into.is_base64_error, true, "decode_into(large) throws base64_avx2::Error",
                         "true", file, line, ctx);
            if (into.is_base64_error) {
                expect_eq_at(static_cast<int>(into.code), static_cast<int>(expected.code),
                             "decode_into(large) Error::code()", "reference.code", file, line, ctx);
                expect_eq_at(into.index, expected.index, "decode_into(large) Error::index()",
                             "reference.index", file, line, ctx);
                expect_true_at(!into.message.empty(),
                               "decode_into(large) Error::what() non-empty", file, line, ctx);
            }
        }
    }

    // Exact capacity.
    {
        const DecodeIntoCall into = call_decode_into(input, options, exact_capacity, fill);
        expect_eq_at(into.threw, !expected.ok, "decode_into(exact) throws", "reference rejects",
                     file, line, ctx);
        if (expected.ok && !into.threw) {
            expect_eq_at(into.written, exact_capacity, "decode_into(exact) return",
                         "reference.output.size()", file, line, ctx);
            expect_eq_at(into.buffer, expected.output, "decode_into(exact) buffer",
                         "reference.output", file, line, ctx);
        } else if (!expected.ok && into.threw) {
            expect_eq_at(into.is_base64_error, true, "decode_into(exact) throws base64_avx2::Error",
                         "true", file, line, ctx);
            if (into.is_base64_error) {
                expect_eq_at(static_cast<int>(into.code), static_cast<int>(expected.code),
                             "decode_into(exact) Error::code()", "reference.code", file, line, ctx);
                expect_eq_at(into.index, expected.index, "decode_into(exact) Error::index()",
                             "reference.index", file, line, ctx);
            }
        }
    }

    // Invalid input with zero-capacity output: the input error always wins.
    if (!expected.ok) {
        const DecodeIntoCall into = call_decode_into(input, options, 0, fill);
        expect_eq_at(into.threw, true, "decode_into(cap=0) throws", "true", file, line, ctx);
        expect_eq_at(into.is_base64_error, true,
                     "decode_into(cap=0) throws base64_avx2::Error", "true", file, line, ctx);
        if (into.is_base64_error) {
            expect_eq_at(static_cast<int>(into.code), static_cast<int>(expected.code),
                         "decode_into(cap=0) Error::code()", "reference.code", file, line, ctx);
            expect_eq_at(into.index, expected.index, "decode_into(cap=0) Error::index()",
                         "reference.index", file, line, ctx);
            expect_true_at(into.code != base64_avx2::ErrorCode::Ok,
                           "decode_into(cap=0) Error::code() != Ok", file, line, ctx);
            expect_true_at(!into.message.empty(),
                           "decode_into(cap=0) Error::what() non-empty", file, line, ctx);
        }
    }

    // Valid input with a non-empty result and one byte less than required.
    if (expected.ok && exact_capacity > 0) {
        const std::size_t capacity = exact_capacity - 1;
        const DecodeIntoCall into = call_decode_into(input, options, capacity, fill);
        expect_eq_at(into.threw, true, "decode_into(too small) throws", "true", file, line, ctx);
        expect_eq_at(into.is_base64_error, true,
                     "decode_into(too small) throws base64_avx2::Error", "true", file, line, ctx);
        if (into.is_base64_error) {
            expect_eq_at(static_cast<int>(into.code),
                         static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall),
                         "decode_into(too small) Error::code()", "OutputTooSmall", file, line, ctx);
            expect_eq_at(into.index, base64_avx2::npos,
                         "decode_into(too small) Error::index()", "base64_avx2::npos", file, line, ctx);
            expect_true_at(into.message.find("required") != std::string::npos,
                           "decode_into(too small) what() contains \"required\"", file, line,
                           ctx + " what=" + testfw::describe(into.message));
            expect_eq_at(into.buffer, std::string(capacity, fill),
                         "decode_into(too small) output untouched", "sentinel buffer", file, line,
                         ctx);
        }
    }
}

// Explicit (reference-free) assertion that input is valid and decodes to exactly
// expected_output, exercising validate/decode/decode_into.
inline void expect_valid_explicit(std::string_view input, base64_avx2::Alphabet alphabet,
                                  base64_avx2::DecodePadding padding, bool canonical,
                                  std::string_view expected_output, const char* file, int line,
                                  std::string_view note = {}) {
    const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
    std::string ctx = "[" + decode_context(alphabet, padding, canonical) + "] input=";
    ctx += testfw::describe(input);
    if (!note.empty()) {
        ctx += " note=";
        ctx += note;
    }

    expect_eq_at(base64_avx2::validate(input, options), true, "validate(input, options)", "true", file,
                 line, ctx);
    const DecodeCall call = call_decode(input, options);
    expect_eq_at(call.threw, false, "decode(input, options) throws", "false", file, line, ctx);
    if (!call.threw) {
        expect_eq_at(call.value, std::string(expected_output), "decode(input, options)",
                     "explicit expected output", file, line, ctx);
    }

    // Exact-capacity span inside a larger guarded backing buffer.
    {
        constexpr char guard = '\x7E';
        const std::size_t offset = 2;
        std::string backing(expected_output.size() + offset + 9, guard);
        bool threw = false;
        std::size_t written = 0;
        try {
            written = base64_avx2::decode_into(
                std::span<char>(backing.data() + offset, expected_output.size()), input, options);
        } catch (...) {
            threw = true;
        }
        expect_eq_at(threw, false, "decode_into(exact) throws", "false", file, line, ctx);
        if (!threw) {
            expect_eq_at(written, expected_output.size(), "decode_into(exact) return",
                         "expected output size", file, line, ctx);
            expect_eq_at(backing.substr(offset, expected_output.size()),
                         std::string(expected_output), "decode_into(exact) span content",
                         "explicit expected output", file, line, ctx);
            expect_eq_at(backing.substr(0, offset), std::string(offset, guard),
                         "decode_into(exact) prefix guards", "untouched", file, line, ctx);
            expect_eq_at(backing.substr(offset + expected_output.size()), std::string(9, guard),
                         "decode_into(exact) suffix guards", "untouched", file, line, ctx);
        }
    }

    // Oversized output span with a sentinel tail.
    {
        constexpr char fill = '\xCD';
        const std::size_t capacity = expected_output.size() + 17;
        const DecodeIntoCall into = call_decode_into(input, options, capacity, fill);
        expect_eq_at(into.threw, false, "decode_into(extra) throws", "false", file, line, ctx);
        if (!into.threw) {
            expect_eq_at(into.written, expected_output.size(), "decode_into(extra) return",
                         "expected output size", file, line, ctx);
            expect_eq_at(into.buffer.substr(0, expected_output.size()),
                         std::string(expected_output), "decode_into(extra) prefix",
                         "explicit expected output", file, line, ctx);
            expect_eq_at(into.buffer.substr(expected_output.size()),
                         std::string(17, fill), "decode_into(extra) tail", "untouched sentinel",
                         file, line, ctx);
        }
    }

    // Valid non-empty output with a buffer one byte too small: OutputTooSmall,
    // index()==npos, "required" and the required byte count in what(), and the
    // output buffer must be left completely untouched.
    if (!expected_output.empty()) {
        constexpr char fill = '\xCD';
        const std::size_t capacity = expected_output.size() - 1;
        const DecodeIntoCall into = call_decode_into(input, options, capacity, fill);
        expect_eq_at(into.threw, true, "decode_into(too small) throws", "true", file, line, ctx);
        expect_eq_at(into.is_base64_error, true,
                     "decode_into(too small) throws base64_avx2::Error", "true", file, line, ctx);
        if (into.is_base64_error) {
            expect_eq_at(static_cast<int>(into.code),
                         static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall),
                         "decode_into(too small) Error::code()", "OutputTooSmall", file, line, ctx);
            expect_eq_at(into.index, base64_avx2::npos,
                         "decode_into(too small) Error::index()", "base64_avx2::npos", file, line, ctx);
            expect_true_at(into.message.find("required") != std::string::npos,
                           "decode_into(too small) what() contains \"required\"", file, line,
                           ctx + " what=" + testfw::describe(into.message));
            expect_true_at(into.message.find(std::to_string(expected_output.size())) !=
                               std::string::npos,
                           "decode_into(too small) what() contains required byte count", file, line,
                           ctx + " what=" + testfw::describe(into.message));
            expect_eq_at(into.buffer, std::string(capacity, fill),
                         "decode_into(too small) output untouched", "sentinel buffer", file, line,
                         ctx);
        }
    }
}

// Explicit (reference-free) assertion that input is rejected with expected_code
// at expected_index by validate/decode/decode_into; the input error must win
// over OutputTooSmall for every output capacity.
inline void expect_error_explicit(std::string_view input, base64_avx2::Alphabet alphabet,
                                  base64_avx2::DecodePadding padding, bool canonical,
                                  base64_avx2::ErrorCode expected_code, std::size_t expected_index,
                                  const char* file, int line, std::string_view note = {}) {
    const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
    std::string ctx = "[" + decode_context(alphabet, padding, canonical) + "] input=";
    ctx += testfw::describe(input);
    if (!note.empty()) {
        ctx += " note=";
        ctx += note;
    }

    expect_eq_at(base64_avx2::validate(input, options), false, "validate(input, options)", "false",
                 file, line, ctx);
    const DecodeCall call = call_decode(input, options);
    expect_eq_at(call.threw, true, "decode(input, options) throws", "true", file, line, ctx);
    if (call.threw) {
        expect_eq_at(call.is_base64_error, true, "decode throws base64_avx2::Error", "true", file, line,
                     ctx);
        if (call.is_base64_error) {
            expect_eq_at(static_cast<int>(call.code), static_cast<int>(expected_code),
                         "decode Error::code()", testfw::error_code_name(expected_code), file, line,
                         ctx);
            expect_eq_at(call.index, expected_index, "decode Error::index()",
                         testfw::index_text(expected_index), file, line, ctx);
            expect_true_at(call.code != base64_avx2::ErrorCode::Ok, "decode Error::code() != Ok", file,
                           line, ctx);
            expect_true_at(!call.message.empty(), "decode Error::what() non-empty", file, line, ctx);
        }
    }

    for (const std::size_t capacity : {std::size_t{0}, std::size_t{1}, std::size_t{64}}) {
        constexpr char fill = '\xCD';
        const DecodeIntoCall into = call_decode_into(input, options, capacity, fill);
        const std::string cap_text = " (capacity " + std::to_string(capacity) + ")";
        expect_eq_at(into.threw, true, std::string("decode_into throws") + cap_text, "true", file,
                     line, ctx);
        expect_eq_at(into.is_base64_error, true,
                     std::string("decode_into throws base64_avx2::Error") + cap_text, "true", file, line,
                     ctx);
        if (into.is_base64_error) {
            expect_eq_at(static_cast<int>(into.code), static_cast<int>(expected_code),
                         std::string("decode_into Error::code()") + cap_text,
                         testfw::error_code_name(expected_code), file, line, ctx);
            expect_eq_at(into.index, expected_index,
                         std::string("decode_into Error::index()") + cap_text,
                         testfw::index_text(expected_index), file, line, ctx);
            expect_true_at(into.code != base64_avx2::ErrorCode::Ok,
                           std::string("decode_into Error::code() != Ok") + cap_text, file, line,
                           ctx);
            expect_true_at(!into.message.empty(),
                           std::string("decode_into Error::what() non-empty") + cap_text, file,
                           line, ctx);
        }
    }
}

} // namespace testhelp

#define CHECK_ENCODE(input, alphabet, padded)                                                    \
    ::testhelp::check_encode_variation((input), (alphabet), (padded), __FILE__, __LINE__,         \
                                       std::string_view())

#define CHECK_ENCODE_CTX(input, alphabet, padded, label)                                         \
    ::testhelp::check_encode_variation((input), (alphabet), (padded), __FILE__, __LINE__, (label))

#define CHECK_DECODE(input, alphabet, padding, canonical)                                        \
    ::testhelp::check_decode_variation((input),                                                  \
                                       ::testhelp::DecodeVariation{(alphabet), (padding),          \
                                                                    (canonical)},                  \
                                       __FILE__, __LINE__, std::string_view())

#define CHECK_DECODE_CTX(input, alphabet, padding, canonical, label)                             \
    ::testhelp::check_decode_variation((input),                                                  \
                                       ::testhelp::DecodeVariation{(alphabet), (padding),          \
                                                                    (canonical)},                  \
                                       __FILE__, __LINE__, (label))

#define CHECK_DECODE_ALL(input)                                                                  \
    do {                                                                                          \
        for (const ::testhelp::DecodeVariation& testhelp_variation :                               \
             ::testhelp::all_decode_variations()) {                                               \
            ::testhelp::check_decode_variation((input), testhelp_variation, __FILE__, __LINE__);  \
        }                                                                                         \
    } while (false)

#define CHECK_ENCODE_ALL(input)                                                                  \
    do {                                                                                          \
        for (const ::testhelp::EncodeVariation& testhelp_variation :                               \
             ::testhelp::all_encode_variations()) {                                               \
            ::testhelp::check_encode_variation((input), testhelp_variation.alphabet,               \
                                               testhelp_variation.padded, __FILE__, __LINE__);    \
        }                                                                                         \
    } while (false)

#define EXPECT_VALID_EXPLICIT(input, alphabet, padding, canonical, output)                       \
    ::testhelp::expect_valid_explicit((input), (alphabet), (padding), (canonical), (output),      \
                                      __FILE__, __LINE__, std::string_view())

#define EXPECT_VALID_EXPLICIT_CTX(input, alphabet, padding, canonical, output, note)             \
    ::testhelp::expect_valid_explicit((input), (alphabet), (padding), (canonical), (output),      \
                                      __FILE__, __LINE__, (note))

#define EXPECT_ERROR_EXPLICIT(input, alphabet, padding, canonical, code, index)                  \
    ::testhelp::expect_error_explicit((input), (alphabet), (padding), (canonical), (code),        \
                                      (index), __FILE__, __LINE__, std::string_view())

#define EXPECT_ERROR_EXPLICIT_CTX(input, alphabet, padding, canonical, code, index, note)        \
    ::testhelp::expect_error_explicit((input), (alphabet), (padding), (canonical), (code),        \
                                      (index), __FILE__, __LINE__, (note))
