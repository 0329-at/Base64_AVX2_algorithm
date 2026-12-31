// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <string>
#include <string_view>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

constexpr char kStandardAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr char kUrlSafeAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string zeros(std::size_t count) { return std::string(count, '\0'); }

} // namespace

TEST(Canonical, DocumentedExamples) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // "AB==" and "AAB=" have valid structure but non-zero unused bits.
        EXPECT_ERROR_EXPLICIT("AB==", alphabet, Required, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AB==", alphabet, Required, false, zeros(1));
        EXPECT_ERROR_EXPLICIT("AB==", alphabet, Optional, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AB==", alphabet, Optional, false, zeros(1));
        EXPECT_ERROR_EXPLICIT("AB==", alphabet, Omitted, true, InvalidPadding, 2);
        EXPECT_ERROR_EXPLICIT("AB==", alphabet, Omitted, false, InvalidPadding, 2);

        EXPECT_ERROR_EXPLICIT("AAB=", alphabet, Required, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AAB=", alphabet, Required, false, zeros(2));
        EXPECT_ERROR_EXPLICIT("AAB=", alphabet, Optional, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AAB=", alphabet, Optional, false, zeros(2));
        EXPECT_ERROR_EXPLICIT("AAB=", alphabet, Omitted, true, InvalidPadding, 3);
        EXPECT_ERROR_EXPLICIT("AAB=", alphabet, Omitted, false, InvalidPadding, 3);

        // Unpadded variants.
        EXPECT_ERROR_EXPLICIT("AB", alphabet, Required, true, InvalidLength, 2);
        EXPECT_ERROR_EXPLICIT("AB", alphabet, Required, false, InvalidLength, 2);
        EXPECT_ERROR_EXPLICIT("AB", alphabet, Optional, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AB", alphabet, Optional, false, zeros(1));
        EXPECT_ERROR_EXPLICIT("AB", alphabet, Omitted, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AB", alphabet, Omitted, false, zeros(1));

        EXPECT_ERROR_EXPLICIT("AAB", alphabet, Required, true, InvalidLength, 3);
        EXPECT_ERROR_EXPLICIT("AAB", alphabet, Required, false, InvalidLength, 3);
        EXPECT_ERROR_EXPLICIT("AAB", alphabet, Optional, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AAB", alphabet, Optional, false, zeros(2));
        EXPECT_ERROR_EXPLICIT("AAB", alphabet, Omitted, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AAB", alphabet, Omitted, false, zeros(2));
    }
    for (const std::string input : {"AB==", "AAB=", "AB", "AAB"}) {
        CHECK_DECODE_ALL(input);
    }
}

TEST(Canonical, NonZeroTrailingBitsWithNonZeroOutput) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // "AQ==" is canonical and decodes to 0x01; "AR==" redirects the low bits.
        EXPECT_VALID_EXPLICIT("AQ==", alphabet, Required, true, testhelp::bytes({0x01}));
        EXPECT_VALID_EXPLICIT("AQ==", alphabet, Required, false, testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AR==", alphabet, Required, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AR==", alphabet, Required, false, testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AR==", alphabet, Optional, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AR==", alphabet, Optional, false, testhelp::bytes({0x01}));

        // "AQI=" is canonical (0x01, 0x02); "AQJ=" has non-zero unused bits.
        EXPECT_VALID_EXPLICIT("AQI=", alphabet, Required, true, testhelp::bytes({0x01, 0x02}));
        EXPECT_VALID_EXPLICIT("AQI=", alphabet, Required, false, testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AQJ=", alphabet, Required, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AQJ=", alphabet, Required, false, testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AQJ=", alphabet, Optional, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AQJ=", alphabet, Optional, false, testhelp::bytes({0x01, 0x02}));

        // Unpadded forms.
        EXPECT_VALID_EXPLICIT("AQ", alphabet, Optional, true, testhelp::bytes({0x01}));
        EXPECT_VALID_EXPLICIT("AQ", alphabet, Omitted, true, testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AR", alphabet, Optional, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AR", alphabet, Optional, false, testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AR", alphabet, Omitted, true, NonCanonical, 1);
        EXPECT_VALID_EXPLICIT("AR", alphabet, Omitted, false, testhelp::bytes({0x01}));
        EXPECT_VALID_EXPLICIT("AQI", alphabet, Optional, true, testhelp::bytes({0x01, 0x02}));
        EXPECT_VALID_EXPLICIT("AQI", alphabet, Omitted, true, testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AQJ", alphabet, Optional, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AQJ", alphabet, Optional, false, testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AQJ", alphabet, Omitted, true, NonCanonical, 2);
        EXPECT_VALID_EXPLICIT("AQJ", alphabet, Omitted, false, testhelp::bytes({0x01, 0x02}));
    }

    // URL-safe alphabet-specific characters: '-' = 62, '_' = 63.
    EXPECT_ERROR_EXPLICIT("A-==", UrlSafe, Required, true, NonCanonical, 1);
    EXPECT_VALID_EXPLICIT("A-==", UrlSafe, Required, false, testhelp::bytes({0x03}));
    EXPECT_ERROR_EXPLICIT("A-_=", UrlSafe, Required, true, NonCanonical, 2);
    EXPECT_VALID_EXPLICIT("A-_=", UrlSafe, Required, false, testhelp::bytes({0x03, 0xEF}));
    EXPECT_ERROR_EXPLICIT("A-_", UrlSafe, Optional, true, NonCanonical, 2);
    EXPECT_VALID_EXPLICIT("A-_", UrlSafe, Optional, false, testhelp::bytes({0x03, 0xEF}));
    EXPECT_ERROR_EXPLICIT("A-_", UrlSafe, Omitted, true, NonCanonical, 2);
    EXPECT_VALID_EXPLICIT("A-_", UrlSafe, Omitted, false, testhelp::bytes({0x03, 0xEF}));

    // Standard alphabet-specific characters: '+' = 62, '/' = 63.
    EXPECT_ERROR_EXPLICIT("A+==", Standard, Required, true, NonCanonical, 1);
    EXPECT_VALID_EXPLICIT("A+==", Standard, Required, false, testhelp::bytes({0x03}));
    EXPECT_ERROR_EXPLICIT("A+/=", Standard, Required, true, NonCanonical, 2);
    EXPECT_VALID_EXPLICIT("A+/=", Standard, Required, false, testhelp::bytes({0x03, 0xEF}));

    // The wrong alphabet rejects the character before any canonical check.
    EXPECT_ERROR_EXPLICIT("A+==", UrlSafe, Required, true, InvalidCharacter, 1);
    EXPECT_ERROR_EXPLICIT("A+==", UrlSafe, Required, false, InvalidCharacter, 1);
    EXPECT_ERROR_EXPLICIT("A-==", Standard, Required, true, InvalidCharacter, 1);
    EXPECT_ERROR_EXPLICIT("A-==", Standard, Required, false, InvalidCharacter, 1);

    for (const std::string input : {"AQ==", "AR==", "AQI=", "AQJ=", "AQ", "AR", "AQI", "AQJ",
                                     "A-==", "A-_=", "A-_", "A+==", "A+/="}) {
        CHECK_DECODE_ALL(input);
    }
}

TEST(Canonical, ExhaustiveFinalCharacterTwoCharQuantum) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        const std::string table =
            alphabet == Standard ? std::string(kStandardAlphabet) : std::string(kUrlSafeAlphabet);
        for (std::size_t value = 0; value < 64; ++value) {
            const char final_char = table[value];
            const bool canonical_ok = (value & 0x0Fu) == 0;
            const std::string expected(1, static_cast<char>(value >> 4));

            std::string padded = "A";
            padded.push_back(final_char);
            padded += "==";
            if (canonical_ok) {
                EXPECT_VALID_EXPLICIT(padded, alphabet, Required, true, expected);
                EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, true, expected);
            } else {
                EXPECT_ERROR_EXPLICIT(padded, alphabet, Required, true, NonCanonical, 1);
                EXPECT_ERROR_EXPLICIT(padded, alphabet, Optional, true, NonCanonical, 1);
            }
            EXPECT_VALID_EXPLICIT(padded, alphabet, Required, false, expected);
            EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, false, expected);
            EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, 2);
            EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, false, InvalidPadding, 2);

            std::string unpadded = "A";
            unpadded.push_back(final_char);
            EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Required, true, InvalidLength, 2);
            EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Required, false, InvalidLength, 2);
            if (canonical_ok) {
                EXPECT_VALID_EXPLICIT(unpadded, alphabet, Optional, true, expected);
                EXPECT_VALID_EXPLICIT(unpadded, alphabet, Omitted, true, expected);
            } else {
                EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Optional, true, NonCanonical, 1);
                EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Omitted, true, NonCanonical, 1);
            }
            EXPECT_VALID_EXPLICIT(unpadded, alphabet, Optional, false, expected);
            EXPECT_VALID_EXPLICIT(unpadded, alphabet, Omitted, false, expected);

            CHECK_DECODE_CTX(padded, alphabet, Required, true, "rem=2 exhaustive");
            CHECK_DECODE_CTX(unpadded, alphabet, Optional, true, "rem=2 exhaustive");
        }
    }
}

TEST(Canonical, ExhaustiveFinalCharacterThreeCharQuantum) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        const std::string table =
            alphabet == Standard ? std::string(kStandardAlphabet) : std::string(kUrlSafeAlphabet);
        for (std::size_t value = 0; value < 64; ++value) {
            const char final_char = table[value];
            const bool canonical_ok = (value & 0x03u) == 0;
            const std::string expected = testhelp::bytes({0x00, static_cast<int>(value >> 2)});

            std::string padded = "AA";
            padded.push_back(final_char);
            padded += "=";
            if (canonical_ok) {
                EXPECT_VALID_EXPLICIT(padded, alphabet, Required, true, expected);
                EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, true, expected);
            } else {
                EXPECT_ERROR_EXPLICIT(padded, alphabet, Required, true, NonCanonical, 2);
                EXPECT_ERROR_EXPLICIT(padded, alphabet, Optional, true, NonCanonical, 2);
            }
            EXPECT_VALID_EXPLICIT(padded, alphabet, Required, false, expected);
            EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, false, expected);
            EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, 3);
            EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, false, InvalidPadding, 3);

            std::string unpadded = "AA";
            unpadded.push_back(final_char);
            EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Required, true, InvalidLength, 3);
            EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Required, false, InvalidLength, 3);
            if (canonical_ok) {
                EXPECT_VALID_EXPLICIT(unpadded, alphabet, Optional, true, expected);
                EXPECT_VALID_EXPLICIT(unpadded, alphabet, Omitted, true, expected);
            } else {
                EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Optional, true, NonCanonical, 2);
                EXPECT_ERROR_EXPLICIT(unpadded, alphabet, Omitted, true, NonCanonical, 2);
            }
            EXPECT_VALID_EXPLICIT(unpadded, alphabet, Optional, false, expected);
            EXPECT_VALID_EXPLICIT(unpadded, alphabet, Omitted, false, expected);

            CHECK_DECODE_CTX(padded, alphabet, Required, true, "rem=3 exhaustive");
            CHECK_DECODE_CTX(unpadded, alphabet, Optional, true, "rem=3 exhaustive");
        }
    }
}

TEST(Canonical, IndexIsFinalPayloadCharacterNotInputEnd) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // Six payload characters: index 5, not 7 (the input length is 8).
        EXPECT_ERROR_EXPLICIT("AAAAAB==", alphabet, Required, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAB==", alphabet, Required, false, zeros(4));
        EXPECT_ERROR_EXPLICIT("AAAAAB==", alphabet, Optional, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAB==", alphabet, Optional, false, zeros(4));
        // Seven payload characters: index 6, not 7.
        EXPECT_ERROR_EXPLICIT("AAAAAAB=", alphabet, Required, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAAB=", alphabet, Required, false, zeros(5));
        EXPECT_ERROR_EXPLICIT("AAAAAAB=", alphabet, Optional, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAAB=", alphabet, Optional, false, zeros(5));
        // Unpadded variants.
        EXPECT_ERROR_EXPLICIT("AAAAAB", alphabet, Optional, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAB", alphabet, Optional, false, zeros(4));
        EXPECT_ERROR_EXPLICIT("AAAAAB", alphabet, Omitted, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAB", alphabet, Omitted, false, zeros(4));
        EXPECT_ERROR_EXPLICIT("AAAAAAB", alphabet, Optional, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAAB", alphabet, Optional, false, zeros(5));
        EXPECT_ERROR_EXPLICIT("AAAAAAB", alphabet, Omitted, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAAB", alphabet, Omitted, false, zeros(5));

        // Same positioning with non-zero decoded bytes.
        EXPECT_VALID_EXPLICIT("AAAAAQ==", alphabet, Required, true, zeros(3) + testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AAAAAR==", alphabet, Required, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAR==", alphabet, Required, false,
                              zeros(3) + testhelp::bytes({0x01}));
        EXPECT_VALID_EXPLICIT("AAAAAQI=", alphabet, Required, true,
                              zeros(3) + testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AAAAAQJ=", alphabet, Required, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAQJ=", alphabet, Required, false,
                              zeros(3) + testhelp::bytes({0x01, 0x02}));
        EXPECT_ERROR_EXPLICIT("AAAAAR", alphabet, Optional, true, NonCanonical, 5);
        EXPECT_VALID_EXPLICIT("AAAAAR", alphabet, Optional, false,
                              zeros(3) + testhelp::bytes({0x01}));
        EXPECT_ERROR_EXPLICIT("AAAAAQJ", alphabet, Optional, true, NonCanonical, 6);
        EXPECT_VALID_EXPLICIT("AAAAAQJ", alphabet, Optional, false,
                              zeros(3) + testhelp::bytes({0x01, 0x02}));
    }
    for (const std::string input : {"AAAAAB==", "AAAAAAB=", "AAAAAB", "AAAAAAB", "AAAAAR==",
                                     "AAAAAQJ=", "AAAAAR", "AAAAAQJ"}) {
        CHECK_DECODE_ALL(input);
    }
}

TEST(Canonical, InvalidPayloadCharacterPrecedesNonCanonical) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // 'B' at index 1 would be NonCanonical, but the invalid character at index 2 wins.
        EXPECT_ERROR_EXPLICIT("AB$=", alphabet, Required, true, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("AB$=", alphabet, Required, false, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("AB$=", alphabet, Optional, true, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("AB$=", alphabet, Optional, false, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("AB$", alphabet, Optional, true, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("AB$", alphabet, Omitted, true, InvalidCharacter, 2);
        EXPECT_ERROR_EXPLICIT("A$B=", alphabet, Required, true, InvalidCharacter, 1);
        EXPECT_ERROR_EXPLICIT("A$B", alphabet, Optional, false, InvalidCharacter, 1);
        EXPECT_ERROR_EXPLICIT("AAB$", alphabet, Required, true, InvalidCharacter, 3);
        EXPECT_ERROR_EXPLICIT("AAB$", alphabet, Required, false, InvalidCharacter, 3);
        EXPECT_ERROR_EXPLICIT("B$==", alphabet, Required, true, InvalidCharacter, 1);
        EXPECT_ERROR_EXPLICIT("B$==", alphabet, Required, false, InvalidCharacter, 1);
        // The final payload character itself is invalid.
        EXPECT_ERROR_EXPLICIT("AAAAAB$=", alphabet, Required, true, InvalidCharacter, 6);
        EXPECT_ERROR_EXPLICIT("AAAAAB$==", alphabet, Required, true, InvalidLength, 9);
        EXPECT_ERROR_EXPLICIT("AAAAAB$==", alphabet, Optional, true, InvalidLength, 9);
        EXPECT_ERROR_EXPLICIT("AAAAAB$==", alphabet, Omitted, true, InvalidLength, 9);
        // '=' inside the payload is InvalidPadding and also precedes NonCanonical.
        EXPECT_ERROR_EXPLICIT("AB==", alphabet, Required, true, NonCanonical, 1);
        EXPECT_ERROR_EXPLICIT("A=B=", alphabet, Required, true, InvalidPadding, 1);
        EXPECT_ERROR_EXPLICIT("A=B=", alphabet, Required, false, InvalidPadding, 1);
        EXPECT_ERROR_EXPLICIT("AB=A", alphabet, Required, true, InvalidPadding, 2);
        EXPECT_ERROR_EXPLICIT("AB=A", alphabet, Optional, true, InvalidPadding, 2);
    }
    for (const std::string input : {"AB$=", "AB$", "A$B=", "AAB$", "B$==", "AAAAAB$=", "AAAAAB$==",
                                     "A=B=", "AB=A"}) {
        CHECK_DECODE_ALL(input);
    }
}

TEST(Canonical, FullQuantaAreNeverCanonicalChecked) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // Any 4-character payload is canonical regardless of the last character.
        for (const char* input : {"AAAA", "AABB", "ABBB", "AAAQ", "AAAB", "BAAA", "////", "____",
                                  "A+/A", "A-_A"}) {
            const std::string text(input);
            if (alphabet == Standard && text.find_first_of("-_") != std::string::npos) continue;
            if (alphabet == UrlSafe && text.find_first_of("+/") != std::string::npos) continue;
            EXPECT_TRUE(base64_avx2::validate(text, {alphabet, Required, true}));
            EXPECT_TRUE(base64_avx2::validate(text, {alphabet, Required, false}));
            CHECK_DECODE_CTX(text, alphabet, Required, true, "full quantum");
            CHECK_DECODE_CTX(text, alphabet, Required, false, "full quantum");
        }
    }
    CHECK_DECODE_ALL("AABB");
    CHECK_DECODE_ALL("ABBB");
    CHECK_DECODE_ALL("AAAQ");
    CHECK_DECODE_ALL("////");
    CHECK_DECODE_ALL("____");
}
