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

TEST(EncodeSizes, ZeroTo600AllOptionsAndAllDecodePolicies) {
    for (std::size_t length = 0; length <= 600; ++length) {
        const std::string data =
            testhelp::pattern_bytes(length, static_cast<std::uint32_t>(0x1000u + length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                CHECK_ENCODE_CTX(data, alphabet, padded, "length sweep 0..600");
                for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
                    for (const bool canonical : {true, false}) {
                        CHECK_DECODE_CTX(encoded, alphabet, padding, canonical,
                                         "length sweep 0..600");
                    }
                }
                // The canonical decoding of an encoder output always yields the input.
                const base64_avx2::DecodePadding matching = padded ? Required : Omitted;
                EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, matching, true}), data)
                    << " " << testhelp::encode_context(alphabet, padded) << " length=" << length;
                EXPECT_TRUE(base64_avx2::validate(encoded, {alphabet, matching, true}));
                EXPECT_EQ(base64_avx2::decode(encoded, {alphabet, Optional, true}), data)
                    << " " << testhelp::encode_context(alphabet, padded) << " length=" << length;
            }
        }
    }
}

TEST(EncodeSizes, BlockBoundaryLengths) {
    const std::vector<std::size_t> lengths = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18, 23, 24, 25, 26, 27,
        31, 32, 33, 34, 35, 36, 41, 42, 43, 44, 47, 48, 49, 50, 51, 55, 56, 57,
        63, 64, 65, 66, 67, 68, 71, 72, 73, 74, 75, 76, 95, 96, 97, 98, 99,
        127, 128, 129, 130, 131, 143, 144, 145, 146, 147, 191, 192, 193,
        255, 256, 257, 258, 259, 511, 512, 513, 514, 515, 1023, 1024, 1025,
        1535, 1536, 1537, 2047, 2048, 2049, 4095, 4096, 4097};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x5A5A0000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                CHECK_ENCODE_CTX(data, alphabet, padded, "block boundary length");
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                CHECK_DECODE_ALL(encoded);
            }
        }
    }
}

TEST(EncodeSizes, PaddedLengthRules) {
    // padded == true: output length is a multiple of 4 and equals encoded_size(n, true).
    for (std::size_t length = 0; length <= 300; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0x1234u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            const std::string encoded = base64_avx2::encode(data, {alphabet, true});
            EXPECT_EQ(encoded.size() % 4, std::size_t{0}) << " length=" << length;
            EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(length, true)) << " length=" << length;
            const std::size_t padding_count =
                (length % 3 == 1) ? 2 : (length % 3 == 2) ? 1 : 0;
            for (std::size_t i = 0; i < padding_count; ++i) {
                EXPECT_EQ(encoded[encoded.size() - 1 - i], '=') << " length=" << length;
            }
            // The first '=' is always at encoded.size() - padding_count; strings
            // without a partial final quantum contain no '=' at all.
            if (padding_count > 0) {
                EXPECT_EQ(encoded.find('='), encoded.size() - padding_count)
                    << " length=" << length;
            } else {
                EXPECT_EQ(encoded.find('='), std::string::npos) << " length=" << length;
            }
        }
    }
}

TEST(EncodeSizes, UnpaddedLengthRules) {
    for (std::size_t length = 0; length <= 300; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0x9999u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            const std::string encoded = base64_avx2::encode(data, {alphabet, false});
            EXPECT_EQ(encoded.find('='), std::string::npos)
                << " unpadded output must never contain '=', length=" << length;
            EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(length, false)) << " length=" << length;
            const std::size_t rem = length % 3;
            const std::size_t expected_rem = rem == 0 ? 0 : rem + 1;
            EXPECT_EQ(encoded.size() % 4, expected_rem) << " length=" << length;
        }
    }
}
