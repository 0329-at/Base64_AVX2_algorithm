// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

base64_avx2::DecodePadding matching_policy(bool padded) { return padded ? Required : Omitted; }

void expect_output_too_small(base64_avx2::DecodeOptions options, const std::string& encoded,
                             std::size_t expected_size, const std::string& label) {
    std::string buffer(expected_size - 1, '\xCD');
    const testfw::ErrorReport report = testfw::capture_error([&]() {
        base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), encoded, options);
    });
    EXPECT_TRUE(report.threw) << label;
    EXPECT_TRUE(report.is_base64_error) << label;
    if (report.is_base64_error) {
        EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall)) << label;
        EXPECT_EQ(report.index, base64_avx2::npos) << label;
        EXPECT_NE(report.message.find("required"), std::string::npos) << label;
        EXPECT_NE(report.message.find(std::to_string(expected_size)), std::string::npos) << label;
    }
    EXPECT_EQ(buffer, std::string(expected_size - 1, '\xCD')) << label;
}

} // namespace

TEST(Boundaries, OneKiBAndNeighbors) {
    for (const std::size_t length : {std::size_t{1023}, std::size_t{1024}, std::size_t{1025}}) {
        const std::string data = testhelp::pattern_bytes(length, 0x1B00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string label = testhelp::encode_context(alphabet, padded) +
                                          " length=" + std::to_string(length);
                CHECK_ENCODE_CTX(data, alphabet, padded, "1 KiB boundary");
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                EXPECT_EQ(encoded, ref::encode(data, alphabet, padded)) << label;
                EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(length, padded)) << label;
                CHECK_DECODE_ALL(encoded);
                const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
                EXPECT_EQ(base64_avx2::decode(encoded, options), data) << label;
                EXPECT_TRUE(base64_avx2::validate(encoded, options)) << label;
                EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, Optional, true}), data) << label;

                const std::size_t capacity = base64_avx2::decoded_size_max(encoded.size());
                EXPECT_GE(capacity, length) << label;
                std::string buffer(capacity, '\xCD');
                const std::size_t written = base64_avx2::decode_into(
                    std::span<char>(buffer.data(), buffer.size()), encoded, options);
                EXPECT_EQ(written, length) << label;
                EXPECT_EQ(buffer.substr(0, length), data) << label;
                EXPECT_EQ(buffer.substr(length), std::string(capacity - length, '\xCD')) << label;
                expect_output_too_small(options, encoded, length, label);
            }
        }
    }
}

TEST(Boundaries, SixtyFourKiBAllOptions) {
    const std::string data = testhelp::pattern_bytes(65536, 0x6400u);
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const bool padded : {true, false}) {
            const std::string label = testhelp::encode_context(alphabet, padded) + " 64 KiB";
            CHECK_ENCODE_CTX(data, alphabet, padded, "64 KiB");
            const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
            EXPECT_EQ(encoded, ref::encode(data, alphabet, padded)) << label;
            EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(65536, padded)) << label;
            EXPECT_EQ(encoded.size(), padded ? std::size_t{87384} : std::size_t{87382}) << label;

            CHECK_DECODE_ALL(encoded);

            const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
            EXPECT_TRUE(base64_avx2::validate(encoded, options)) << label;
            EXPECT_EQ(base64_avx2::decode(encoded, options), data) << label;
            EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, Optional, true}), data) << label;

            // Exact-capacity decode_into.
            std::string exact(data.size(), '\xAA');
            const std::size_t exact_written = base64_avx2::decode_into(
                std::span<char>(exact.data(), exact.size()), encoded, options);
            EXPECT_EQ(exact_written, data.size()) << label;
            EXPECT_EQ(exact, data) << label;

            // Larger buffer: trailing space stays untouched.
            constexpr char fill = '\xCD';
            const std::size_t capacity = base64_avx2::decoded_size_max(encoded.size());
            EXPECT_GE(capacity, data.size()) << label;
            std::string larger(capacity, fill);
            const std::size_t larger_written = base64_avx2::decode_into(
                std::span<char>(larger.data(), larger.size()), encoded, options);
            EXPECT_EQ(larger_written, data.size()) << label;
            EXPECT_EQ(larger.substr(0, data.size()), data) << label;
            EXPECT_EQ(larger.substr(data.size()), std::string(capacity - data.size(), fill))
                << label;

            expect_output_too_small(options, encoded, data.size(), label);
        }
    }
}

TEST(Boundaries, SixtyFourKiBNeighbors) {
    for (const std::size_t length : {std::size_t{65535}, std::size_t{65536}, std::size_t{65537}}) {
        const std::string data = testhelp::pattern_bytes(length, 0x1C00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string label = testhelp::encode_context(alphabet, padded) +
                                          " length=" + std::to_string(length);
                CHECK_ENCODE_CTX(data, alphabet, padded, "64 KiB neighbor");
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                EXPECT_EQ(encoded, ref::encode(data, alphabet, padded)) << label;
                EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(length, padded)) << label;
                const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
                EXPECT_EQ(base64_avx2::decode(encoded, options), data) << label;
                EXPECT_TRUE(base64_avx2::validate(encoded, options)) << label;
                EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, Optional, true}), data) << label;
                CHECK_DECODE_CTX(encoded, alphabet, matching_policy(padded), true, label);
                CHECK_DECODE_CTX(encoded, alphabet, Optional, true, label);
                CHECK_DECODE_CTX(encoded, alphabet, Omitted, true, label);
                CHECK_DECODE_CTX(encoded, alphabet, Optional, false, label);
            }
        }
    }
}

TEST(Boundaries, SixtyFourKiBInvalidPayloadCharacters) {
    const std::string data = testhelp::pattern_bytes(65536, 0x1D00u);
    const std::string padded_std = base64_avx2::encode(data, {Standard, true});
    const std::size_t n = padded_std.size();
    REQUIRE_EQ(n, std::size_t{87384});
    REQUIRE_EQ(padded_std.substr(n - 2), std::string("=="));
    // The final payload character is at n - 3; data_len is n - 2.
    const std::vector<std::size_t> payload_positions = {
        0, 1, 30, 31, 32, 33, 63, 64, 65, 1023, 1024, n / 2, n - 34, n - 33, n - 32, n - 5, n - 4,
        n - 3};
    for (const std::size_t position : payload_positions) {
        std::string invalid = padded_std;
        invalid[position] = '$';
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Required, true, InvalidCharacter, position);
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Optional, true, InvalidCharacter, position);
        CHECK_DECODE_CTX(invalid, Standard, Required, true, "64 KiB invalid character");
        CHECK_DECODE_CTX(invalid, Standard, Omitted, true, "64 KiB invalid character");
    }
    for (const std::size_t position : {std::size_t{1}, std::size_t{31}, std::size_t{32},
                                       std::size_t{64}, std::size_t{1024}, n - 34, n - 5}) {
        std::string misplaced_padding = padded_std;
        misplaced_padding[position] = '=';
        EXPECT_ERROR_EXPLICIT(misplaced_padding, Standard, Required, true, InvalidPadding, position);
        EXPECT_ERROR_EXPLICIT(misplaced_padding, Standard, Optional, true, InvalidPadding, position);
        EXPECT_ERROR_EXPLICIT(misplaced_padding, Standard, Omitted, true, InvalidPadding, position);
        CHECK_DECODE_CTX(misplaced_padding, Standard, Required, true, "64 KiB misplaced padding");
    }
    // Non-canonical trailing bits in the final quantum after the SIMD blocks.
    // Pick a replacement character with the same high two bits as the original
    // final payload character but with a non-zero unused low bit, so the
    // canonical == false decoding still yields the original data.
    {
        const std::string table =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const std::size_t original_index = table.find(padded_std[n - 3]);
        REQUIRE(original_index != std::string::npos);
        REQUIRE_EQ(original_index & 0x0Fu, std::size_t{0});
        std::string non_canonical = padded_std;
        non_canonical[n - 3] = table[original_index | 0x01u];
        EXPECT_ERROR_EXPLICIT(non_canonical, Standard, Required, true, NonCanonical, n - 3);
        EXPECT_ERROR_EXPLICIT(non_canonical, Standard, Optional, true, NonCanonical, n - 3);
        EXPECT_VALID_EXPLICIT(non_canonical, Standard, Required, false, data);
        EXPECT_VALID_EXPLICIT(non_canonical, Standard, Optional, false, data);
        EXPECT_ERROR_EXPLICIT(non_canonical, Standard, Omitted, false, InvalidPadding, n - 2);
    }
    // Invalid character at every lane of the first SIMD block.
    for (std::size_t lane = 0; lane < 32; ++lane) {
        std::string invalid = padded_std;
        invalid[lane] = '$';
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Required, true, InvalidCharacter, lane);
        invalid[lane] = '#';
        invalid[64 + lane] = '$';
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Required, true, InvalidCharacter, lane);
        std::string only_second = padded_std;
        only_second[64 + lane] = '$';
        EXPECT_ERROR_EXPLICIT(only_second, Standard, Required, true, InvalidCharacter, 64 + lane);
    }
}

TEST(Boundaries, SixtyFourKiBUnpaddedUrlSafeInvalidCharacters) {
    const std::string data = testhelp::pattern_bytes(65536, 0x1E00u);
    const std::string encoded = base64_avx2::encode(data, {UrlSafe, false});
    const std::size_t n = encoded.size();
    REQUIRE_EQ(n, std::size_t{87382});
    REQUIRE_EQ(n % 4, std::size_t{2});
    for (const std::size_t position : {std::size_t{0}, std::size_t{31}, std::size_t{32},
                                       std::size_t{63}, std::size_t{64}, std::size_t{65},
                                       std::size_t{1024}, n / 2, n - 33, n - 2, n - 1}) {
        std::string invalid = encoded;
        invalid[position] = '$';
        EXPECT_ERROR_EXPLICIT(invalid, UrlSafe, Optional, true, InvalidCharacter, position);
        EXPECT_ERROR_EXPLICIT(invalid, UrlSafe, Omitted, true, InvalidCharacter, position);
    }
    // '=' inside an unpadded payload: mid-string is InvalidPadding, a trailing '='
    // makes Optional take the padded branch and fail the length check first.
    for (const std::size_t position : {std::size_t{1}, std::size_t{31}, std::size_t{32},
                                       std::size_t{64}, std::size_t{1024}, n - 2}) {
        std::string misplaced = encoded;
        misplaced[position] = '=';
        EXPECT_ERROR_EXPLICIT(misplaced, UrlSafe, Optional, true, InvalidPadding, position);
        EXPECT_ERROR_EXPLICIT(misplaced, UrlSafe, Omitted, true, InvalidPadding, position);
    }
    {
        std::string trailing = encoded;
        trailing[n - 1] = '=';
        EXPECT_ERROR_EXPLICIT(trailing, UrlSafe, Optional, true, InvalidLength, n);
        EXPECT_ERROR_EXPLICIT(trailing, UrlSafe, Omitted, true, InvalidPadding, n - 1);
        EXPECT_ERROR_EXPLICIT(trailing, UrlSafe, Required, true, InvalidLength, n);
    }
    // Cross-alphabet rejection of URL-safe-specific characters inside SIMD blocks.
    const std::string with_special = base64_avx2::encode(testhelp::bytes({0xFB, 0xEF, 0xBE}), {UrlSafe, true});
    EXPECT_EQ(with_special, std::string("----"));
    EXPECT_ERROR_EXPLICIT(with_special, Standard, Required, true, InvalidCharacter, 0);
    for (const std::size_t position : {std::size_t{31}, std::size_t{32}, std::size_t{63},
                                       std::size_t{64}, std::size_t{95}}) {
        std::string invalid(96, 'A');
        invalid[position] = '-';
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Optional, false, InvalidCharacter, position);
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Required, true, InvalidCharacter, position);
        invalid[position] = '_';
        EXPECT_ERROR_EXPLICIT(invalid, Standard, Optional, false, InvalidCharacter, position);
    }
}

TEST(Boundaries, LargeSizeFormulaChecks) {
    EXPECT_EQ(base64_avx2::encoded_size(65536, true), std::size_t{87384});
    EXPECT_EQ(base64_avx2::encoded_size(65536, false), std::size_t{87382});
    EXPECT_EQ(base64_avx2::decoded_size_max(87384), std::size_t{65538});
    EXPECT_EQ(base64_avx2::decoded_size_max(87382), std::size_t{65536});
    const std::string data = testhelp::pattern_bytes(65536, 0x1F00u);
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const bool padded : {true, false}) {
            const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
            EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(65536, padded));
            EXPECT_GE(base64_avx2::decoded_size_max(encoded.size()), data.size());
            EXPECT_EQ(base64_avx2::decoded_size_max(encoded.size()),
                      ref::decoded_size_max(encoded.size()));
        }
    }
}
