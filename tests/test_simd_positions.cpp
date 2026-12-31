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

std::string zeros(std::size_t count) { return std::string(count, '\0'); }

} // namespace

TEST(SimdPositions, InvalidCharacterAndPaddingAtEveryPositionOfPaddedPayload) {
    for (const std::size_t length : {std::size_t{32}, std::size_t{36}, std::size_t{48},
                                     std::size_t{64}, std::size_t{96}, std::size_t{128}}) {
        for (std::size_t position = 0; position < length; ++position) {
            for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                std::string invalid(length, 'A');
                invalid[position] = '$';
                EXPECT_ERROR_EXPLICIT(invalid, alphabet, Required, true, InvalidCharacter, position);

                std::string padded(length, 'A');
                padded[position] = '=';
                if (position + 1 == length) {
                    // A single trailing '=' is valid padding for a three-character quantum.
                    EXPECT_VALID_EXPLICIT(padded, alphabet, Required, true,
                                          zeros((length - 1) / 4 * 3 + 2));
                    EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, true,
                                          zeros((length - 1) / 4 * 3 + 2));
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, position);
                } else {
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Required, true, InvalidPadding, position);
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Optional, true, InvalidPadding, position);
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, position);
                }
            }
        }
        std::string last_invalid(length - 1, 'A');
        last_invalid.push_back('$');
        CHECK_DECODE_ALL(last_invalid);
    }
}

TEST(SimdPositions, InvalidCharacterAndPaddingAtSampledPositionsOfUnpaddedPayload) {
    const std::size_t lengths[] = {34, 35, 48, 63, 64, 66, 67, 96, 98, 99};
    for (const std::size_t length : lengths) {
        const std::size_t raw_positions[] = {0,  1,  2,  30, 31, 32, 33, 34, 46,
                                             47, 48, 49, 62, 63, 64, 65, 0,  0};
        for (std::size_t index = 0; index < 18; ++index) {
            std::size_t position = raw_positions[index];
            if (index == 16) position = length - 2;
            if (index == 17) position = length - 1;
            if (position >= length) continue;
            for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                std::string invalid(length, 'A');
                invalid[position] = '$';
                EXPECT_ERROR_EXPLICIT(invalid, alphabet, Optional, true, InvalidCharacter, position);
                EXPECT_ERROR_EXPLICIT(invalid, alphabet, Omitted, true, InvalidCharacter, position);

                std::string padded(length, 'A');
                padded[position] = '=';
                if (position + 1 == length) {
                    if (length % 4 == 0) {
                        EXPECT_VALID_EXPLICIT(padded, alphabet, Optional, true,
                                              zeros((length - 1) / 4 * 3 + 2));
                    } else {
                        // Optional treats a trailing '=' as padded form and checks n % 4.
                        EXPECT_ERROR_EXPLICIT(padded, alphabet, Optional, true, InvalidLength,
                                              length);
                    }
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, position);
                } else {
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Optional, true, InvalidPadding, position);
                    EXPECT_ERROR_EXPLICIT(padded, alphabet, Omitted, true, InvalidPadding, position);
                }
            }
            std::string invalid_for_reference(length, 'A');
            invalid_for_reference[position] = '$';
            CHECK_DECODE_ALL(invalid_for_reference);
        }
    }
}

TEST(SimdPositions, FirstInvalidCharacterWinsAcrossBlocks) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        for (std::size_t lane = 0; lane < 32; ++lane) {
            {
                std::string input(160, 'A');
                input[lane] = '$';
                input[32 + lane] = '#';
                EXPECT_ERROR_EXPLICIT(input, alphabet, Required, true, InvalidCharacter, lane);
            }
            {
                std::string input(160, 'A');
                input[32 + lane] = '$';
                input[64 + ((lane + 17) % 32)] = '#';
                EXPECT_ERROR_EXPLICIT(input, alphabet, Required, true, InvalidCharacter, 32 + lane);
            }
            {
                std::string input(160, 'A');
                input[64 + lane] = '$';
                input[128 + ((lane + 5) % 32)] = '#';
                EXPECT_ERROR_EXPLICIT(input, alphabet, Required, true, InvalidCharacter, 64 + lane);
            }
            {
                std::string input(160, 'A');
                input[128 + lane] = '$';
                EXPECT_ERROR_EXPLICIT(input, alphabet, Required, true, InvalidCharacter, 128 + lane);
            }
        }
    }
}

TEST(SimdPositions, NonCanonicalTailAfterVectorBlocks) {
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        // Unpadded length 34 = 32 payload characters + 2-character quantum.
        const std::string unpadded_34 = testhelp::repeat("A", 32) + "AB";
        EXPECT_ERROR_EXPLICIT(unpadded_34, alphabet, Optional, true, NonCanonical, 33);
        EXPECT_ERROR_EXPLICIT(unpadded_34, alphabet, Omitted, true, NonCanonical, 33);
        EXPECT_VALID_EXPLICIT(unpadded_34, alphabet, Optional, false, zeros(25));
        EXPECT_VALID_EXPLICIT(unpadded_34, alphabet, Omitted, false, zeros(25));
        EXPECT_ERROR_EXPLICIT(unpadded_34, alphabet, Required, true, InvalidLength, 34);
        EXPECT_ERROR_EXPLICIT(unpadded_34, alphabet, Required, false, InvalidLength, 34);

        // Unpadded length 35 = 32 payload characters + 3-character quantum.
        const std::string unpadded_35 = testhelp::repeat("A", 32) + "AAB";
        EXPECT_ERROR_EXPLICIT(unpadded_35, alphabet, Optional, true, NonCanonical, 34);
        EXPECT_ERROR_EXPLICIT(unpadded_35, alphabet, Omitted, true, NonCanonical, 34);
        EXPECT_VALID_EXPLICIT(unpadded_35, alphabet, Optional, false, zeros(26));
        EXPECT_VALID_EXPLICIT(unpadded_35, alphabet, Omitted, false, zeros(26));

        // Padded length 36 = 32 payload characters + 2-character quantum + "==".
        const std::string padded_36 = testhelp::repeat("A", 32) + "AB==";
        EXPECT_ERROR_EXPLICIT(padded_36, alphabet, Required, true, NonCanonical, 33);
        EXPECT_ERROR_EXPLICIT(padded_36, alphabet, Optional, true, NonCanonical, 33);
        EXPECT_VALID_EXPLICIT(padded_36, alphabet, Required, false, zeros(25));
        EXPECT_VALID_EXPLICIT(padded_36, alphabet, Optional, false, zeros(25));
        EXPECT_ERROR_EXPLICIT(padded_36, alphabet, Omitted, true, InvalidPadding, 34);
        EXPECT_ERROR_EXPLICIT(padded_36, alphabet, Omitted, false, InvalidPadding, 34);

        // Padded length 36 with a three-character quantum: "A...A" + "AAB=".
        const std::string padded_3 = testhelp::repeat("A", 32) + "AAB=";
        EXPECT_ERROR_EXPLICIT(padded_3, alphabet, Required, true, NonCanonical, 34);
        EXPECT_ERROR_EXPLICIT(padded_3, alphabet, Optional, true, NonCanonical, 34);
        EXPECT_VALID_EXPLICIT(padded_3, alphabet, Required, false, zeros(26));
        EXPECT_VALID_EXPLICIT(padded_3, alphabet, Optional, false, zeros(26));
        EXPECT_ERROR_EXPLICIT(padded_3, alphabet, Omitted, true, InvalidPadding, 35);

        // 66 and 67 characters exercise two vector blocks plus a partial quantum.
        const std::string long_66 = testhelp::repeat("A", 64) + "AB";
        EXPECT_ERROR_EXPLICIT(long_66, alphabet, Optional, true, NonCanonical, 65);
        EXPECT_VALID_EXPLICIT(long_66, alphabet, Omitted, false, zeros(49));
        const std::string long_67 = testhelp::repeat("A", 64) + "AAB";
        EXPECT_ERROR_EXPLICIT(long_67, alphabet, Omitted, true, NonCanonical, 66);
        EXPECT_VALID_EXPLICIT(long_67, alphabet, Optional, false, zeros(50));

        // Invalid payload character in the final quantum precedes NonCanonical.
        const std::string invalid_before_canonical = testhelp::repeat("A", 32) + "AB$=";
        EXPECT_ERROR_EXPLICIT(invalid_before_canonical, alphabet, Required, true, InvalidCharacter,
                              34);
        EXPECT_ERROR_EXPLICIT(invalid_before_canonical, alphabet, Optional, true, InvalidCharacter,
                              34);
        const std::string padding_before_canonical = testhelp::repeat("A", 32) + "A=B=";
        EXPECT_ERROR_EXPLICIT(padding_before_canonical, alphabet, Required, true, InvalidPadding, 33);
    }
    for (const std::string& input : {
             testhelp::repeat("A", 32) + "AB", testhelp::repeat("A", 32) + "AAB",
             testhelp::repeat("A", 32) + "AB==", testhelp::repeat("A", 32) + "AAB=",
             testhelp::repeat("A", 64) + "AB", testhelp::repeat("A", 64) + "AAB",
             testhelp::repeat("A", 32) + "AB$=", testhelp::repeat("A", 32) + "A=B="}) {
        CHECK_DECODE_ALL(input);
    }
}

TEST(SimdPositions, RoundTripsAroundBlockAndQuantumBoundaries) {
    const std::size_t lengths[] = {31, 32, 33, 34, 35, 36, 47, 48, 49, 63, 64, 65,
                                   95, 96, 97, 127, 128, 129};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0xDD00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                CHECK_ENCODE_CTX(data, alphabet, padded, "SIMD boundary round trip");
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                CHECK_DECODE_ALL(encoded);
                EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, Optional, true}), data)
                    << " " << testhelp::encode_context(alphabet, padded) << " length=" << length;
            }
        }
    }
}
