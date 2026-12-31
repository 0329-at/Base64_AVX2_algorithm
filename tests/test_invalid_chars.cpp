// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

std::string zeros(std::size_t count) { return std::string(count, '\0'); }

// Computes expected validity and bytes with the independent reference for a
// byte placed at one position of an otherwise all-'A' input of length 64/96,
// then checks validate/decode/decode_into against it.
void check_byte_in_block(unsigned byte, base64_avx2::Alphabet alphabet, std::size_t length,
                         std::size_t position) {
    REQUIRE(position < length);
    REQUIRE(length % 4 == 0);
    std::string input(length, 'A');
    input[position] = static_cast<char>(static_cast<unsigned char>(byte));
    const base64_avx2::DecodeOptions options{alphabet, Required, true};
    const ref::DecodeOutcome expected = ref::decode(input, alphabet, Required, true);
    const std::string ctx = "byte=" + std::to_string(byte) +
                            " alphabet=" + std::string(testhelp::alphabet_name(alphabet)) +
                            " position=" + std::to_string(position) +
                            " length=" + std::to_string(length);

    EXPECT_EQ(base64_avx2::validate(input, options), expected.ok) << ctx;
    const testhelp::DecodeCall call = testhelp::call_decode(input, options);
    EXPECT_EQ(call.threw, !expected.ok) << ctx;
    if (expected.ok) {
        EXPECT_FALSE(call.threw) << ctx;
        if (!call.threw) EXPECT_EQ(call.value, expected.output) << ctx;
        std::string out(expected.output.size(), '\xCD');
        const std::size_t written =
            base64_avx2::decode_into(std::span<char>(out.data(), out.size()), input, options);
        EXPECT_EQ(written, expected.output.size()) << ctx;
        EXPECT_EQ(out, expected.output) << ctx;
    } else if (call.threw) {
        EXPECT_TRUE(call.is_base64_error) << ctx;
        if (call.is_base64_error) {
            EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(expected.code)) << ctx;
            EXPECT_EQ(call.index, expected.index) << ctx;
            EXPECT_FALSE(call.message.empty()) << ctx;
        }
    }
}

} // namespace

TEST(InvalidChars, All256BytesInsideSimdBlocks) {
    // 64 payload characters fill two full 32-byte AVX2 blocks; positions 30/31
    // and 32/33 straddle the vector/tail boundary shapes.
    const std::size_t positions64[] = {0, 1, 7, 15, 16, 23, 24, 30, 31, 32, 33, 47, 48, 49, 62, 63};
    for (unsigned byte = 0; byte < 256; ++byte) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const std::size_t position : positions64) {
                check_byte_in_block(byte, alphabet, 64, position);
            }
        }
    }
    // 96 payload characters cover a third vector block; 63/64/65 and 95 test
    // the second/third block boundary and the tail.
    const std::size_t positions96[] = {63, 64, 65, 95};
    for (unsigned byte = 0; byte < 256; ++byte) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const std::size_t position : positions96) {
                check_byte_in_block(byte, alphabet, 96, position);
            }
        }
    }
}

TEST(InvalidChars, AtSignAndBacktickAreInvalidAtEveryBlockPosition) {
    // Regression lock for the AVX2 nibble lookup: '@' (0x40) and '`' (0x60)
    // must be rejected at every offset, including each SIMD lane and both sides
    // of the 32-byte block boundary.
    for (const unsigned byte : {0x40u, 0x60u}) {
        for (std::size_t position = 0; position < 64; ++position) {
            std::string input(64, 'A');
            input[position] = static_cast<char>(static_cast<unsigned char>(byte));
            for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                for (const base64_avx2::DecodePadding padding : {Required, Optional, Omitted}) {
                    const base64_avx2::DecodeOptions options{alphabet, padding, true};
                    const std::string ctx = "byte=" + std::to_string(byte) +
                                            " position=" + std::to_string(position) +
                                            " " + testhelp::decode_context(alphabet, padding, true);
                    EXPECT_FALSE(base64_avx2::validate(input, options)) << ctx;
                    const testhelp::DecodeCall call = testhelp::call_decode(input, options);
                    EXPECT_TRUE(call.threw) << ctx;
                    if (call.threw) {
                        EXPECT_TRUE(call.is_base64_error) << ctx;
                        if (call.is_base64_error) {
                            EXPECT_EQ(static_cast<int>(call.code),
                                      static_cast<int>(InvalidCharacter)) << ctx;
                            EXPECT_EQ(call.index, position) << ctx;
                        }
                    }
                }
            }
        }
    }
}

TEST(InvalidChars, LowercasePIsValidAtEveryBlockPosition) {
    // Regression lock: 'p' (0x70) must decode correctly in every SIMD lane as well.
    for (std::size_t position = 0; position < 64; ++position) {
        std::string input(64, 'A');
        input[position] = 'p';
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            const base64_avx2::DecodeOptions options{alphabet, Required, true};
            const std::string ctx = "position=" + std::to_string(position) + " " +
                                    testhelp::decode_context(alphabet, Required, true);
            const ref::DecodeOutcome expected = ref::decode(input, alphabet, Required, true);
            EXPECT_TRUE(expected.ok) << ctx;
            EXPECT_TRUE(base64_avx2::validate(input, options)) << ctx;
            const std::string decoded = base64_avx2::decode(input, options);
            EXPECT_EQ(decoded, expected.output) << ctx;
            EXPECT_EQ(decoded.size(), std::size_t{48}) << ctx;
            // 'p' maps to value 41 (0x29); the affected output byte is not zero.
            EXPECT_NE(decoded, zeros(48)) << ctx;
        }
    }
}

TEST(InvalidChars, WhitespaceIsRejectedAtEveryBlockPosition) {
    const char whitespace[] = {' ', '\t', '\n', '\r', '\v', '\f'};
    for (const char ch : whitespace) {
        for (std::size_t position = 0; position < 64; ++position) {
            std::string input(64, 'A');
            input[position] = ch;
            for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                const base64_avx2::DecodeOptions options{alphabet, Required, true};
                const std::string ctx = "byte=" + std::to_string(static_cast<unsigned char>(ch)) +
                                        " position=" + std::to_string(position) + " " +
                                        testhelp::decode_context(alphabet, Required, true);
                EXPECT_FALSE(base64_avx2::validate(input, options)) << ctx;
                const testhelp::DecodeCall call = testhelp::call_decode(input, options);
                EXPECT_TRUE(call.threw) << ctx;
                if (call.threw && call.is_base64_error) {
                    EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(InvalidCharacter)) << ctx;
                    EXPECT_EQ(call.index, position) << ctx;
                }
            }
        }
        // Cross-check the reference on representative offsets.
        for (const std::size_t position : {std::size_t{0}, std::size_t{31}, std::size_t{32},
                                           std::size_t{63}}) {
            std::string input(64, 'A');
            input[position] = ch;
            CHECK_DECODE_ALL(input);
        }
    }
}

TEST(InvalidChars, OtherAlphabetCharactersAtEveryBlockPosition) {
    // Standard rejects '-' and '_'; URL-safe rejects '+' and '/'.
    for (const char ch : {'-', '_'}) {
        for (std::size_t position = 0; position < 64; ++position) {
            std::string input(64, 'A');
            input[position] = ch;
            EXPECT_ERROR_EXPLICIT(input, Standard, Required, true, InvalidCharacter, position);
        }
    }
    for (const char ch : {'+', '/'}) {
        for (std::size_t position = 0; position < 64; ++position) {
            std::string input(64, 'A');
            input[position] = ch;
            EXPECT_ERROR_EXPLICIT(input, UrlSafe, Required, true, InvalidCharacter, position);
        }
    }
    // The same characters are valid in their own alphabet, including at lane positions.
    for (const char ch : {'-', '_'}) {
        for (const std::size_t position : {std::size_t{0}, std::size_t{30}, std::size_t{31},
                                           std::size_t{32}, std::size_t{33}, std::size_t{63}}) {
            std::string input(64, 'A');
            input[position] = ch;
            const base64_avx2::DecodeOptions options{UrlSafe, Required, true};
            EXPECT_TRUE(base64_avx2::validate(input, options)) << " position=" << position;
            EXPECT_EQ(base64_avx2::decode(input, options),
                      ref::decode(input, UrlSafe, Required, true).output)
                << " position=" << position;
        }
    }
    for (const char ch : {'+', '/'}) {
        for (const std::size_t position : {std::size_t{0}, std::size_t{30}, std::size_t{31},
                                           std::size_t{32}, std::size_t{33}, std::size_t{63}}) {
            std::string input(64, 'A');
            input[position] = ch;
            const base64_avx2::DecodeOptions options{Standard, Required, true};
            EXPECT_TRUE(base64_avx2::validate(input, options)) << " position=" << position;
            EXPECT_EQ(base64_avx2::decode(input, options),
                      ref::decode(input, Standard, Required, true).output)
                << " position=" << position;
        }
    }
}

TEST(InvalidChars, MisplacedPaddingSweepPaddedLengths) {
    for (const std::size_t length : {std::size_t{4}, std::size_t{8}, std::size_t{12},
                                     std::size_t{36}, std::size_t{64}}) {
        for (std::size_t position = 0; position < length; ++position) {
            std::string input(length, 'A');
            input[position] = '=';
            for (const bool canonical : {true, false}) {
                if (position == length - 1) {
                    // One trailing '=' is valid padding for a 3-character final quantum.
                    const std::string expected = zeros((length - 1) / 4 * 3 + 2);
                    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                        EXPECT_VALID_EXPLICIT(input, alphabet, Required, canonical, expected);
                        EXPECT_VALID_EXPLICIT(input, alphabet, Optional, canonical, expected);
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Omitted, canonical, InvalidPadding,
                                              position);
                    }
                } else {
                    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Required, canonical, InvalidPadding,
                                              position);
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Optional, canonical, InvalidPadding,
                                              position);
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Omitted, canonical, InvalidPadding,
                                              position);
                    }
                }
            }
            if (position % 13 == 0 || position + 1 == length) CHECK_DECODE_ALL(input);
        }
    }
}

TEST(InvalidChars, MisplacedPaddingSweepUnpaddedLengths) {
    for (const std::size_t length : {std::size_t{6}, std::size_t{7}, std::size_t{10},
                                     std::size_t{11}, std::size_t{34}, std::size_t{35},
                                     std::size_t{66}, std::size_t{67}}) {
        for (std::size_t position = 0; position < length; ++position) {
            std::string input(length, 'A');
            input[position] = '=';
            for (const bool canonical : {true, false}) {
                for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                    EXPECT_ERROR_EXPLICIT(input, alphabet, Required, canonical, InvalidLength, length);
                    if (position == length - 1) {
                        // Optional sees the trailing '=' and treats this as padded form.
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Optional, canonical, InvalidLength,
                                              length);
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Omitted, canonical, InvalidPadding,
                                              position);
                    } else {
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Optional, canonical, InvalidPadding,
                                              position);
                        EXPECT_ERROR_EXPLICIT(input, alphabet, Omitted, canonical, InvalidPadding,
                                              position);
                    }
                }
            }
            if (position % 11 == 0 || position + 1 == length) CHECK_DECODE_ALL(input);
        }
    }
}

TEST(InvalidChars, EmbeddedNulAtBlockPositions) {
    for (const std::size_t position : {std::size_t{0}, std::size_t{1}, std::size_t{2},
                                       std::size_t{3}, std::size_t{31}, std::size_t{32},
                                       std::size_t{33}, std::size_t{63}}) {
        std::string input(64, 'A');
        input[position] = '\0';
        REQUIRE_EQ(input.size(), std::size_t{64});
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
                EXPECT_ERROR_EXPLICIT(input, alphabet, padding, true, InvalidCharacter, position);
            }
        }
        CHECK_DECODE_ALL(input);
    }
    // NUL at the end of an input whose length is invalid only if structure fails first.
    std::string invalid_length(66, 'A');
    invalid_length[65] = '\0';
    EXPECT_ERROR_EXPLICIT(invalid_length, Standard, Required, true, InvalidLength, 66);
    EXPECT_ERROR_EXPLICIT(invalid_length, Standard, Optional, true, InvalidCharacter, 65);
    EXPECT_ERROR_EXPLICIT(invalid_length, Standard, Omitted, true, InvalidCharacter, 65);
    CHECK_DECODE_ALL(invalid_length);
    std::string rem_one(65, 'A');
    rem_one[64] = '\0';
    EXPECT_ERROR_EXPLICIT(rem_one, Standard, Required, true, InvalidLength, 65);
    EXPECT_ERROR_EXPLICIT(rem_one, Standard, Optional, true, InvalidLength, 65);
    EXPECT_ERROR_EXPLICIT(rem_one, Standard, Omitted, true, InvalidLength, 65);
    CHECK_DECODE_ALL(rem_one);
}

TEST(InvalidChars, ErrorMessagesContainKeyFragments) {
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("Zg=", {Standard, Required, true});
        });
        EXPECT_TRUE(report.threw);
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidLength));
            EXPECT_EQ(report.index, std::size_t{3});
            EXPECT_CONTAINS(report.message, "length");
            EXPECT_CONTAINS(report.message, "3");
            EXPECT_CONTAINS(report.message, "multiple of 4");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("AAAAA", {Standard, Optional, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidLength));
            EXPECT_EQ(report.index, std::size_t{5});
            EXPECT_CONTAINS(report.message, "length");
            EXPECT_CONTAINS(report.message, "5");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("AAAAA", {Standard, Omitted, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidLength));
            EXPECT_EQ(report.index, std::size_t{5});
            EXPECT_CONTAINS(report.message, "length");
            EXPECT_CONTAINS(report.message, "5");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("AAAA$AAA", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidCharacter));
            EXPECT_EQ(report.index, std::size_t{4});
            EXPECT_CONTAINS(report.message, "invalid character");
            EXPECT_CONTAINS(report.message, "'$'");
            EXPECT_CONTAINS(report.message, "position 4");
        }
    }
    {
        const std::string input = testhelp::bytes({0x41, 0x41, 0x41, 0x01});
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode(input, {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidCharacter));
            EXPECT_EQ(report.index, std::size_t{3});
            EXPECT_CONTAINS(report.message, "invalid character");
            EXPECT_CONTAINS(report.message, "\\x01");
            EXPECT_CONTAINS(report.message, "position 3");
        }
    }
    {
        const std::string input = testhelp::bytes({0xFF, 0x41, 0x41, 0x41});
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode(input, {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidCharacter));
            EXPECT_EQ(report.index, std::size_t{0});
            EXPECT_CONTAINS(report.message, "invalid character");
            EXPECT_CONTAINS(report.message, "\\xff");
            EXPECT_CONTAINS(report.message, "position 0");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("A=AA", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidPadding));
            EXPECT_EQ(report.index, std::size_t{1});
            EXPECT_CONTAINS(report.message, "invalid padding");
            EXPECT_CONTAINS(report.message, "position 1");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("====", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidPadding));
            EXPECT_EQ(report.index, std::size_t{0});
            EXPECT_CONTAINS(report.message, "invalid padding");
            EXPECT_CONTAINS(report.message, "position 0");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("AB==", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(NonCanonical));
            EXPECT_EQ(report.index, std::size_t{1});
            EXPECT_CONTAINS(report.message, "canonical");
            EXPECT_CONTAINS(report.message, "position 1");
        }
    }
    {
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode("AAB=", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(NonCanonical));
            EXPECT_EQ(report.index, std::size_t{2});
            EXPECT_CONTAINS(report.message, "canonical");
            EXPECT_CONTAINS(report.message, "position 2");
        }
    }
    {
        std::string output(2, 'x');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(std::span<char>(output.data(), output.size()), "Zm9v",
                                      {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall));
            EXPECT_EQ(report.index, base64_avx2::npos);
            EXPECT_CONTAINS(report.message, "required");
            EXPECT_CONTAINS(report.message, "3");
            EXPECT_CONTAINS(report.message, "2");
            EXPECT_CONTAINS(report.message, "output");
        }
        EXPECT_EQ(output, std::string(2, 'x'));
    }
    {
        std::string output(4, 'y');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::encode_into(std::span<char>(output.data(), output.size()), "hello");
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall));
            EXPECT_EQ(report.index, base64_avx2::npos);
            EXPECT_CONTAINS(report.message, "required");
            EXPECT_CONTAINS(report.message, "8");
            EXPECT_CONTAINS(report.message, "4");
            EXPECT_CONTAINS(report.message, "output");
        }
        EXPECT_EQ(output, std::string(4, 'y'));
    }
}

TEST(InvalidChars, ErrorTypeAndHierarchy) {
    static_assert(std::is_base_of_v<std::invalid_argument, base64_avx2::Error>);
    static_assert(std::is_nothrow_destructible_v<base64_avx2::Error>);
    EXPECT_EQ(base64_avx2::npos, std::numeric_limits<std::size_t>::max());

    base64_avx2::Error direct(InvalidPadding, 7, "custom message");
    EXPECT_EQ(static_cast<int>(direct.code()), static_cast<int>(InvalidPadding));
    EXPECT_EQ(direct.index(), std::size_t{7});
    EXPECT_EQ(std::string(direct.what()), std::string("custom message"));
    const std::invalid_argument& as_base = direct;
    EXPECT_EQ(std::string(as_base.what()), std::string("custom message"));

    EXPECT_THROW_AS(base64_avx2::decode("$AAA"), base64_avx2::Error);
    EXPECT_THROW_AS(base64_avx2::decode("$AAA"), std::invalid_argument);
    EXPECT_THROW_AS(base64_avx2::decode("Zg=", {Standard, Required, true}), base64_avx2::Error);
    EXPECT_THROW_AS(base64_avx2::decode("Zg=", {Standard, Required, true}), std::invalid_argument);
    EXPECT_THROW_AS(base64_avx2::decode("A=AA"), std::invalid_argument);
    EXPECT_THROW_AS(base64_avx2::decode("AB=="), std::invalid_argument);
    EXPECT_THROW_AS(base64_avx2::decode("AAAAA", {Standard, Omitted, true}), std::invalid_argument);

    bool caught = false;
    std::string message;
    try {
        base64_avx2::decode("AAAA$AAA");
    } catch (const std::invalid_argument& error) {
        caught = true;
        message = error.what();
    }
    EXPECT_TRUE(caught);
    EXPECT_CONTAINS(message, "invalid character");

    // Error is thrown under the exact dynamic type base64_avx2::Error as well.
    bool exact_caught = false;
    try {
        base64_avx2::decode("AAAA$AAA");
    } catch (const base64_avx2::Error& error) {
        exact_caught = true;
        EXPECT_EQ(static_cast<int>(error.code()), static_cast<int>(InvalidCharacter));
        EXPECT_EQ(error.index(), std::size_t{4});
    }
    EXPECT_TRUE(exact_caught);
}
