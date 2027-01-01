// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

TEST(ApiConsistency, ValidateDecodeDecodeIntoAlwaysAgree) {
    std::mt19937 rng(0xA11CEu);
    const std::string tokens =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/-_=$ @\t\n";
    for (int iteration = 0; iteration < 400; ++iteration) {
        const std::size_t length = rng() % 90;
        std::string input(length, '\0');
        for (char& ch : input) {
            if (rng() % 5 == 0) {
                ch = static_cast<char>(rng() & 0xFFu);
            } else {
                ch = tokens[rng() % tokens.size()];
            }
        }
        for (const testhelp::DecodeVariation& variation : testhelp::all_decode_variations()) {
            const base64_avx2::DecodeOptions options{variation.alphabet, variation.padding,
                                                variation.canonical};
            const std::string ctx = testhelp::decode_context(variation.alphabet,
                                                             variation.padding,
                                                             variation.canonical) +
                                    " input=" + testfw::describe(input) +
                                    " iteration=" + std::to_string(iteration);
            const bool valid = base64_avx2::validate(input, options);
            const testhelp::DecodeCall call = testhelp::call_decode(input, options);
            EXPECT_EQ(call.threw, !valid) << ctx;
            const std::size_t capacity = input.size() * 2 + 32;
            const testhelp::DecodeIntoCall into =
                testhelp::call_decode_into(input, options, capacity, '\xCD');
            EXPECT_EQ(into.threw, !valid) << ctx;
            if (valid) {
                EXPECT_FALSE(call.threw) << ctx;
                EXPECT_FALSE(into.threw) << ctx;
                if (!call.threw && !into.threw) {
                    EXPECT_EQ(into.written, call.value.size()) << ctx;
                    EXPECT_EQ(into.buffer.substr(0, into.written), call.value) << ctx;
                    EXPECT_EQ(into.buffer.substr(into.written),
                              std::string(capacity - into.written, '\xCD'))
                        << ctx;
                }
            } else if (call.threw && into.threw) {
                EXPECT_TRUE(call.is_base64_error) << ctx;
                EXPECT_TRUE(into.is_base64_error) << ctx;
                if (call.is_base64_error && into.is_base64_error) {
                    EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(into.code)) << ctx;
                    EXPECT_EQ(call.index, into.index) << ctx;
                }
            }
        }
    }
}

TEST(ApiConsistency, ValidateDecodeDecodeIntoAgreeOnMutations) {
    std::mt19937 rng(0xB0B5u);
    for (int iteration = 0; iteration < 150; ++iteration) {
        const std::size_t length = rng() % 120;
        std::string data(length, '\0');
        for (char& ch : data) ch = static_cast<char>(rng() & 0xFFu);
        for (const testhelp::EncodeVariation& encode_variation :
             testhelp::all_encode_variations()) {
            std::string encoded =
                base64_avx2::encode(data, {encode_variation.alphabet, encode_variation.padded});
            const unsigned mutation = rng() % 5;
            if (mutation == 0 && !encoded.empty()) {
                encoded[rng() % encoded.size()] = static_cast<char>(rng() & 0xFFu);
            } else if (mutation == 1) {
                encoded.insert(encoded.begin() + static_cast<std::ptrdiff_t>(rng() % (encoded.size() + 1)),
                               '$');
            } else if (mutation == 2 && !encoded.empty()) {
                encoded.erase(encoded.begin() + static_cast<std::ptrdiff_t>(rng() % encoded.size()));
            } else if (mutation == 3) {
                encoded.push_back('=');
            } else if (mutation == 4 && !encoded.empty()) {
                encoded.resize(rng() % encoded.size());
            }
            for (const testhelp::DecodeVariation& variation :
                 testhelp::all_decode_variations()) {
                const base64_avx2::DecodeOptions options{variation.alphabet, variation.padding,
                                                    variation.canonical};
                const std::string ctx = testhelp::decode_context(variation.alphabet,
                                                                 variation.padding,
                                                                 variation.canonical) +
                                        " input=" + testfw::describe(encoded);
                const bool valid = base64_avx2::validate(encoded, options);
                const testhelp::DecodeCall call = testhelp::call_decode(encoded, options);
                const testhelp::DecodeIntoCall into =
                    testhelp::call_decode_into(encoded, options, encoded.size() * 2 + 16, '\xAB');
                EXPECT_EQ(call.threw, !valid) << ctx;
                EXPECT_EQ(into.threw, !valid) << ctx;
                if (valid) {
                    if (!call.threw && !into.threw) {
                        EXPECT_EQ(into.written, call.value.size()) << ctx;
                        EXPECT_EQ(into.buffer.substr(0, into.written), call.value) << ctx;
                    }
                } else if (call.threw && into.threw && call.is_base64_error &&
                           into.is_base64_error) {
                    EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(into.code)) << ctx;
                    EXPECT_EQ(call.index, into.index) << ctx;
                }
                CHECK_DECODE_CTX(encoded, variation.alphabet, variation.padding,
                                 variation.canonical, "mutation agreement");
            }
        }
    }
}

TEST(ApiConsistency, EveryErrorClassHasExpectedCodeIndexAndMessage) {
    struct Record {
        const char* name;
        testfw::ErrorReport report;
        base64_avx2::ErrorCode code;
        std::size_t index;
    };
    std::string small(2, 'x');
    std::string enc_small(3, 'y');
    Record records[] = {
        {"InvalidLength",
         testfw::capture_error([&]() { base64_avx2::decode("Zg=", {Standard, Required, true}); }),
         InvalidLength, 3},
        {"InvalidCharacter",
         testfw::capture_error([&]() { base64_avx2::decode("$AAA", {Standard, Required, true}); }),
         InvalidCharacter, 0},
        {"InvalidPadding",
         testfw::capture_error([&]() { base64_avx2::decode("A=AA", {Standard, Required, true}); }),
         InvalidPadding, 1},
        {"NonCanonical",
         testfw::capture_error([&]() { base64_avx2::decode("AB==", {Standard, Required, true}); }),
         NonCanonical, 1},
        {"OutputTooSmall(decode_into)",
         testfw::capture_error([&]() {
             base64_avx2::decode_into(std::span<char>(small.data(), small.size()), "Zm9v",
                                       {Standard, Required, true});
         }),
         OutputTooSmall, base64_avx2::npos},
        {"OutputTooSmall(encode_into)",
         testfw::capture_error([&]() {
             base64_avx2::encode_into(std::span<char>(enc_small.data(), enc_small.size()), "hello");
         }),
         OutputTooSmall, base64_avx2::npos},
    };
    for (const Record& record : records) {
        EXPECT_TRUE(record.report.threw) << record.name;
        EXPECT_TRUE(record.report.is_base64_error) << record.name;
        EXPECT_TRUE(record.report.is_invalid_argument) << record.name;
        if (record.report.is_base64_error) {
            EXPECT_NE(static_cast<int>(record.report.code), static_cast<int>(Ok)) << record.name;
            EXPECT_EQ(static_cast<int>(record.report.code), static_cast<int>(record.code)) << record.name;
            EXPECT_EQ(record.report.index, record.index) << record.name;
            EXPECT_FALSE(record.report.message.empty()) << record.name;
        }
    }
    EXPECT_EQ(small, std::string(2, 'x'));
    EXPECT_EQ(enc_small, std::string(3, 'y'));
}

TEST(ApiConsistency, FunctionsAreStatelessAcrossCallsAndErrors) {
    const std::string data = testhelp::pattern_bytes(257, 0xFACEu);
    const std::string encoded_standard = base64_avx2::encode(data, {Standard, true});
    const std::string encoded_urlsafe = base64_avx2::encode(data, {UrlSafe, false});
    EXPECT_EQ(base64_avx2::decode(encoded_standard, {Standard, Required, true}), data);
    EXPECT_EQ(base64_avx2::decode(encoded_urlsafe, {UrlSafe, Omitted, true}), data);
    EXPECT_TRUE(base64_avx2::validate(encoded_standard));
    EXPECT_TRUE(base64_avx2::validate(encoded_urlsafe, {UrlSafe, Omitted, true}));

    // Interleave failures and successes; no state may leak between calls.
    for (int iteration = 0; iteration < 50; ++iteration) {
        EXPECT_THROW_AS(base64_avx2::decode("$AAA", {Standard, Required, true}), base64_avx2::Error);
        EXPECT_THROW_AS(base64_avx2::decode("Zg=", {Standard, Required, true}), base64_avx2::Error);
        EXPECT_THROW_AS(base64_avx2::decode("A=AA", {Standard, Required, true}), base64_avx2::Error);
        EXPECT_THROW_AS(base64_avx2::decode("AB==", {Standard, Required, true}), base64_avx2::Error);
        EXPECT_FALSE(base64_avx2::validate("AAAA$AAA"));
        EXPECT_EQ(base64_avx2::encode(data, {Standard, true}), encoded_standard);
        EXPECT_EQ(base64_avx2::encode(data, {UrlSafe, false}), encoded_urlsafe);
        EXPECT_EQ(base64_avx2::decode(encoded_standard, {Standard, Required, true}), data);
        EXPECT_EQ(base64_avx2::decode(encoded_urlsafe, {UrlSafe, Omitted, true}), data);
        EXPECT_EQ(base64_avx2::encode("hello"), std::string("aGVsbG8="));
        EXPECT_EQ(base64_avx2::decode("aGVsbG8="), std::string("hello"));

        std::string too_small(2, 'x');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(std::span<char>(too_small.data(), too_small.size()),
                                      "Zm9v");
        });
        EXPECT_TRUE(report.is_base64_error);
        std::string buffer(3, 'y');
        EXPECT_EQ(base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), "Zm9v"),
                  std::size_t{3});
        EXPECT_EQ(buffer, std::string("foo"));
        EXPECT_EQ(too_small, std::string(2, 'x'));
    }
}

TEST(ApiConsistency, VersionConstantsAreTwoZeroZero) {
    // v2 is AVX2-only and must no longer expose active_backend() or scalar
    // selection; this suite intentionally references none of the removed API.
    EXPECT_EQ(base64_avx2::version_major, 2);
    EXPECT_EQ(base64_avx2::version_minor, 0);
    EXPECT_EQ(base64_avx2::version_patch, 0);
    EXPECT_EQ(std::string(base64_avx2::version), std::string("2.0.0"));
    const std::string composed = std::to_string(base64_avx2::version_major) + "." +
                                 std::to_string(base64_avx2::version_minor) + "." +
                                 std::to_string(base64_avx2::version_patch);
    EXPECT_EQ(std::string(base64_avx2::version), composed);
    EXPECT_EQ(base64_avx2::npos, static_cast<std::size_t>(-1));
}

TEST(ApiConsistency, InvalidPaddingEnumeratorIsRejectedDefensively) {
    const base64_avx2::DecodePadding invalid_padding = static_cast<base64_avx2::DecodePadding>(7);

    // Empty input stays valid regardless of the padding enumerator.
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        for (const bool canonical : {true, false}) {
            const base64_avx2::DecodeOptions options{alphabet, invalid_padding, canonical};
            const std::string ctx = testhelp::decode_context(alphabet, invalid_padding, canonical);
            EXPECT_TRUE(base64_avx2::validate("", options)) << ctx;
            EXPECT_EQ(base64_avx2::decode("", options), std::string()) << ctx;
            EXPECT_EQ(base64_avx2::decode_into(std::span<char>(), "", options), std::size_t{0}) << ctx;
            std::string buffer(8, '\xCC');
            EXPECT_EQ(base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), "", options),
                      std::size_t{0})
                << ctx;
            EXPECT_EQ(buffer, std::string(8, '\xCC')) << ctx;
        }
    }

    // Non-empty inputs are rejected as InvalidLength at input.size(), before any
    // structural, character, canonical, or output-capacity checks.
    const std::string inputs[] = {
        "A", "Zg=", "AAAA", "$AAA", "AB==", "A=AA", "AAAA====", "AAAAA",
        std::string(64, 'A'), std::string(1, '\0'),
    };
    for (const std::string& input : inputs) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool canonical : {true, false}) {
                const base64_avx2::DecodeOptions options{alphabet, invalid_padding, canonical};
                const std::string ctx = testhelp::decode_context(alphabet, invalid_padding, canonical) +
                                        " input=" + testfw::describe(input);
                EXPECT_FALSE(base64_avx2::validate(input, options)) << ctx;
                const testhelp::DecodeCall call = testhelp::call_decode(input, options);
                EXPECT_TRUE(call.threw) << ctx;
                if (call.threw) {
                    EXPECT_TRUE(call.is_base64_error) << ctx;
                    if (call.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(InvalidLength)) << ctx;
                        EXPECT_EQ(call.index, input.size()) << ctx;
                        EXPECT_FALSE(call.message.empty()) << ctx;
                    }
                }
                for (const std::size_t capacity : {input.size() * 2 + 8, std::size_t{0}}) {
                    std::string buffer(capacity, '\xCD');
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), input,
                                            options);
                    });
                    const std::string cap_ctx = ctx + " capacity=" + std::to_string(capacity);
                    EXPECT_TRUE(report.threw) << cap_ctx;
                    EXPECT_TRUE(report.is_base64_error) << cap_ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidLength))
                            << cap_ctx;
                        EXPECT_EQ(report.index, input.size()) << cap_ctx;
                        EXPECT_FALSE(report.message.empty()) << cap_ctx;
                    }
                }
            }
        }
    }

    // Well-defined padding enumerators keep their documented behavior.
    EXPECT_TRUE(base64_avx2::validate("AAAA", {Standard, Required, true}));
    EXPECT_TRUE(base64_avx2::validate("AAAA", {Standard, Optional, true}));
    EXPECT_TRUE(base64_avx2::validate("AAAA", {Standard, Omitted, true}));
    EXPECT_TRUE(base64_avx2::validate("Zg==", {Standard, Required, true}));
    EXPECT_FALSE(base64_avx2::validate("Zg==", {Standard, Omitted, true}));
    EXPECT_TRUE(base64_avx2::validate("Zg", {Standard, Optional, true}));
    EXPECT_FALSE(base64_avx2::validate("Zg", {Standard, Required, true}));
    EXPECT_FALSE(base64_avx2::validate("$AAA", {Standard, Required, true}));
    EXPECT_EQ(base64_avx2::decode("AAAA", {Standard, Required, true}),
              testhelp::bytes({0x00, 0x00, 0x00}));
    EXPECT_EQ(base64_avx2::decode("Zg==", {Standard, Required, true}), std::string("f"));
}
TEST(ApiConsistency, InvalidAlphabetEnumeratorIsRejectedDefensively) {
    const base64_avx2::Alphabet invalid_alphabet = static_cast<base64_avx2::Alphabet>(7);
    const auto expect_invalid_alphabet = [](const testfw::ErrorReport& report,
                                           const std::string& ctx) {
        EXPECT_TRUE(report.threw) << ctx;
        EXPECT_TRUE(report.is_base64_error) << ctx;
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidAlphabet)) << ctx;
            EXPECT_EQ(report.index, base64_avx2::npos) << ctx;
            EXPECT_FALSE(report.message.empty()) << ctx;
        }
        EXPECT_TRUE(report.is_invalid_argument) << ctx;
    };

    const std::string inputs[] = {"", "A", "Zg==", "AAAA", "$AAA", "AB==", "A=AA",
                                  "AAAA====", std::string(1, '\0')};
    for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
        for (const bool canonical : {true, false}) {
            const base64_avx2::DecodeOptions options{invalid_alphabet, padding, canonical};
            for (const std::string& input : inputs) {
                const std::string ctx = testhelp::decode_context(invalid_alphabet, padding, canonical) +
                                        " input=" + testfw::describe(input);
                EXPECT_FALSE(base64_avx2::validate(input, options)) << ctx;

                const testfw::ErrorReport decode_report = testfw::capture_error([&]() {
                    base64_avx2::decode(input, options);
                });
                expect_invalid_alphabet(decode_report, ctx + " decode");

                for (const std::size_t capacity : {std::size_t{0}, input.size() * 2 + 8}) {
                    std::string buffer(capacity, '\xCD');
                    const testfw::ErrorReport into_report = testfw::capture_error([&]() {
                        base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()),
                                                 input, options);
                    });
                    const std::string cap_ctx = ctx + " capacity=" + std::to_string(capacity);
                    expect_invalid_alphabet(into_report, cap_ctx + " decode_into");
                    EXPECT_EQ(buffer, std::string(capacity, '\xCD')) << cap_ctx;
                }
            }
        }
    }

    // The throwing encode entry points reject an unknown alphabet before any
    // input or output-buffer check, including for empty input and zero capacity.
    for (const bool padded : {true, false}) {
        const base64_avx2::EncodeOptions options{invalid_alphabet, padded};
        for (const std::string& input : inputs) {
            const std::string ctx = testhelp::encode_context(invalid_alphabet, padded) +
                                    " input=" + testfw::describe(input);
            const testfw::ErrorReport encode_report = testfw::capture_error([&]() {
                base64_avx2::encode(input, options);
            });
            expect_invalid_alphabet(encode_report, ctx + " encode");

            const std::size_t capacities[] = {std::size_t{0},
                                             base64_avx2::encoded_size(input.size(), padded),
                                             std::size_t{64}};
            for (const std::size_t capacity : capacities) {
                std::string buffer(capacity, '\xCC');
                const testfw::ErrorReport into_report = testfw::capture_error([&]() {
                    base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), input,
                                             options);
                });
                const std::string cap_ctx = ctx + " capacity=" + std::to_string(capacity);
                expect_invalid_alphabet(into_report, cap_ctx + " encode_into");
                EXPECT_EQ(buffer, std::string(capacity, '\xCC')) << cap_ctx;
            }
        }
    }

    // An unknown alphabet outranks malformed input and an unknown padding.
    {
        const base64_avx2::DecodeOptions options{
            invalid_alphabet, static_cast<base64_avx2::DecodePadding>(7), true};
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("$AAA", options);
        });
        expect_invalid_alphabet(report, "precedence");
        EXPECT_FALSE(base64_avx2::validate("$AAA", options));
    }

    // The two documented alphabets remain accepted.
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        EXPECT_TRUE(base64_avx2::validate("AAAA", {alphabet, Required, true}));
        EXPECT_EQ(base64_avx2::decode("AAAA", {alphabet, Required, true}),
                  testhelp::bytes({0x00, 0x00, 0x00}));
        EXPECT_TRUE(base64_avx2::encode("", {alphabet, true}).empty());
    }
}
