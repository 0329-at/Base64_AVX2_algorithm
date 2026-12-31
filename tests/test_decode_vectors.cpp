// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

struct DecodeVector {
    std::string input;
    std::string output;
};

} // namespace

TEST(DecodeVectors, EmptyInputAllPoliciesAndSizes) {
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
            for (const bool canonical : {true, false}) {
                EXPECT_VALID_EXPLICIT("", alphabet, padding, canonical, "");
            }
        }
    }
    CHECK_DECODE_ALL("");
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
            const base64_avx2::DecodeOptions options{alphabet, padding, true};
            EXPECT_TRUE(base64_avx2::validate("", options));
            EXPECT_EQ(base64_avx2::decode("", options), std::string());
            EXPECT_EQ(base64_avx2::decode_into(std::span<char>(), "", options), std::size_t{0});
            std::string buffer(8, '\xCC');
            EXPECT_EQ(base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), "", options),
                      std::size_t{0});
            EXPECT_EQ(buffer, std::string(8, '\xCC'));
        }
    }
}

TEST(DecodeVectors, StandardAlphabetSpecificCharacters) {
    const DecodeVector cases[] = {
        {"++++", testhelp::bytes({0xFB, 0xEF, 0xBE})},
        {"///+", testhelp::bytes({0xFF, 0xFF, 0xFE})},
        {"////", testhelp::bytes({0xFF, 0xFF, 0xFF})},
        {"+w==", testhelp::bytes({0xFB})},
        {"/w==", testhelp::bytes({0xFF})},
        {"++8=", testhelp::bytes({0xFB, 0xEF})},
        {"//8=", testhelp::bytes({0xFF, 0xFF})},
        {"A+/A", testhelp::bytes({0x03, 0xEF, 0xC0})},
    };
    for (const DecodeVector& vector : cases) {
        EXPECT_VALID_EXPLICIT(vector.input, Standard, Required, true, vector.output);
        EXPECT_VALID_EXPLICIT(vector.input, Standard, Optional, true, vector.output);
        CHECK_DECODE_ALL(vector.input);
    }
}

TEST(DecodeVectors, UrlSafeAlphabetSpecificCharacters) {
    const DecodeVector cases[] = {
        {"----", testhelp::bytes({0xFB, 0xEF, 0xBE})},
        {"___-", testhelp::bytes({0xFF, 0xFF, 0xFE})},
        {"____", testhelp::bytes({0xFF, 0xFF, 0xFF})},
        {"-w==", testhelp::bytes({0xFB})},
        {"_w==", testhelp::bytes({0xFF})},
        {"--8=", testhelp::bytes({0xFB, 0xEF})},
        {"__8=", testhelp::bytes({0xFF, 0xFF})},
        {"A-_A", testhelp::bytes({0x03, 0xEF, 0xC0})},
    };
    for (const DecodeVector& vector : cases) {
        EXPECT_VALID_EXPLICIT(vector.input, UrlSafe, Required, true, vector.output);
        EXPECT_VALID_EXPLICIT(vector.input, UrlSafe, Optional, true, vector.output);
        CHECK_DECODE_ALL(vector.input);
    }
}

TEST(DecodeVectors, QuantumBoundariesHardcoded) {
    const DecodeVector cases[] = {
        {"AAAA", testhelp::bytes({0x00, 0x00, 0x00})},
        {"AAA=", testhelp::bytes({0x00, 0x00})},
        {"AA==", testhelp::bytes({0x00})},
        {"AQID", testhelp::bytes({0x01, 0x02, 0x03})},
        {"AQI=", testhelp::bytes({0x01, 0x02})},
        {"AQ==", testhelp::bytes({0x01})},
        {"Zm9v", std::string("foo")},
        {"Zm8=", std::string("fo")},
        {"Zg==", std::string("f")},
        {"Zm9vYg==", std::string("foob")},
        {"Zm9vYmE=", std::string("fooba")},
        {"Zm9vYmFy", std::string("foobar")},
    };
    for (const DecodeVector& vector : cases) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            EXPECT_VALID_EXPLICIT(vector.input, alphabet, Required, true, vector.output);
            EXPECT_VALID_EXPLICIT(vector.input, alphabet, Optional, true, vector.output);
        }
        CHECK_DECODE_ALL(vector.input);
    }
    const DecodeVector unpadded_cases[] = {
        {"AA", testhelp::bytes({0x00})},
        {"AAA", testhelp::bytes({0x00, 0x00})},
        {"AQ", testhelp::bytes({0x01})},
        {"AQI", testhelp::bytes({0x01, 0x02})},
        {"Zg", std::string("f")},
        {"Zm8", std::string("fo")},
        {"Zm9vYg", std::string("foob")},
        {"Zm9vYmE", std::string("fooba")},
    };
    for (const DecodeVector& vector : unpadded_cases) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            EXPECT_VALID_EXPLICIT(vector.input, alphabet, Optional, true, vector.output);
            EXPECT_VALID_EXPLICIT(vector.input, alphabet, Omitted, true, vector.output);
            EXPECT_ERROR_EXPLICIT(vector.input, alphabet, Required, true, InvalidLength,
                                  vector.input.size());
        }
        CHECK_DECODE_ALL(vector.input);
    }
}

TEST(DecodeVectors, AlphabetIsNeverAutoDetected) {
    // Each standard-specific string is rejected by the URL-safe alphabet at the
    // first alphabet-specific character, and vice versa.
    const std::string standard_only = "AAAA+w//";
    const std::string urlsafe_only = "AAAA-w__";
    EXPECT_ERROR_EXPLICIT("+w==", UrlSafe, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("/w==", UrlSafe, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("++++", UrlSafe, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("///+", UrlSafe, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("-w==", Standard, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("_w==", Standard, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("----", Standard, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT("___-", Standard, Required, true, InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT(standard_only, UrlSafe, Required, false, InvalidCharacter, 4);
    EXPECT_ERROR_EXPLICIT(urlsafe_only, Standard, Required, false, InvalidCharacter, 4);
    EXPECT_VALID_EXPLICIT(standard_only, Standard, Required, false,
                          testhelp::bytes({0x00, 0x00, 0x00, 0xFB, 0x0F, 0xFF}));
    EXPECT_VALID_EXPLICIT(urlsafe_only, UrlSafe, Required, false,
                          testhelp::bytes({0x00, 0x00, 0x00, 0xFB, 0x0F, 0xFF}));
    for (const std::string& input : {standard_only, urlsafe_only}) {
        CHECK_DECODE_ALL(input);
    }
    // Cross-alphabet failures at later offsets (inside the SIMD range).
    for (const std::size_t position : {std::size_t{1}, std::size_t{5}, std::size_t{31},
                                       std::size_t{32}, std::size_t{47}, std::size_t{63}}) {
        std::string text(64, 'A');
        text[position] = '+';
        EXPECT_ERROR_EXPLICIT(text, UrlSafe, Required, true, InvalidCharacter, position);
        CHECK_DECODE_ALL(text);
        text[position] = '-';
        EXPECT_ERROR_EXPLICIT(text, Standard, Required, true, InvalidCharacter, position);
        CHECK_DECODE_ALL(text);
    }
}
