// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

std::string random_bytes(std::mt19937& rng, std::size_t length) {
    std::string data(length, '\0');
    for (char& byte : data) byte = static_cast<char>(rng() & 0xFFu);
    return data;
}

std::string random_tokens(std::mt19937& rng, std::size_t length, std::string_view tokens) {
    std::string text(length, '\0');
    for (char& ch : text) ch = tokens[rng() % tokens.size()];
    return text;
}

} // namespace

TEST(Differential, EncodeRandomBytesAndRoundTrip) {
    std::mt19937 rng(0x5EED0001u);
    for (int iteration = 0; iteration < 200; ++iteration) {
        std::size_t length = rng() % 300;
        if (iteration % 25 == 0) length = 1024 + (rng() % 3072);
        const std::string data = random_bytes(rng, length);
        for (const testhelp::EncodeVariation& encode_variation :
             testhelp::all_encode_variations()) {
            CHECK_ENCODE_CTX(data, encode_variation.alphabet, encode_variation.padded,
                             "differential random bytes");
            const std::string encoded =
                base64_avx2::encode(data, {encode_variation.alphabet, encode_variation.padded});
            for (const testhelp::DecodeVariation& decode_variation :
                 testhelp::all_decode_variations()) {
                CHECK_DECODE_CTX(encoded, decode_variation.alphabet, decode_variation.padding,
                                 decode_variation.canonical,
                                 "differential random bytes roundtrip");
            }
            const base64_avx2::DecodePadding matching =
                encode_variation.padded ? Required : Omitted;
            EXPECT_EQ(base64_avx2::decode(encoded, {encode_variation.alphabet, matching, true}), data)
                << " iteration=" << iteration << " length=" << length;
            EXPECT_EQ(base64_avx2::decode(encoded, {encode_variation.alphabet, Optional, true}), data);
        }
    }
}

TEST(Differential, ArbitraryStringsAgainstReference) {
    std::mt19937 rng(0x5EED0002u);
    const std::string full_tokens =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/-_=$ @\t\n";
    const std::string alphabet_tokens =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::string padding_tokens = "AZgm8=$ -_+\t";
    for (int iteration = 0; iteration < 600; ++iteration) {
        const std::size_t length = rng() % 70;
        std::string input;
        switch (iteration % 4) {
        case 0:
            input = random_tokens(rng, length, full_tokens);
            break;
        case 1:
            input = random_bytes(rng, length);
            break;
        case 2:
            input = random_tokens(rng, length, alphabet_tokens);
            break;
        default:
            input = random_tokens(rng, length, padding_tokens);
            break;
        }
        for (const testhelp::DecodeVariation& variation : testhelp::all_decode_variations()) {
            CHECK_DECODE_CTX(input, variation.alphabet, variation.padding, variation.canonical,
                             "arbitrary string differential");
        }
    }
}

TEST(Differential, ConstructedTokenStringsHitStructuralBranches) {
    std::mt19937 rng(0x5EED0003u);
    const std::string tokens = "AZgm8=$-+_ /";
    for (int iteration = 0; iteration < 1200; ++iteration) {
        const std::size_t length = rng() % 13;
        const std::string input = random_tokens(rng, length, tokens);
        for (const testhelp::DecodeVariation& variation : testhelp::all_decode_variations()) {
            CHECK_DECODE_CTX(input, variation.alphabet, variation.padding, variation.canonical,
                             "constructed token differential");
        }
    }
}

TEST(Differential, EncodeOptionsNeverCrossTalk) {
    // The same bytes encoded under different options must match the reference and
    // must not influence subsequent calls.
    std::mt19937 rng(0x5EED0004u);
    for (int iteration = 0; iteration < 100; ++iteration) {
        const std::string data = random_bytes(rng, rng() % 200);
        const std::string std_padded = base64_avx2::encode(data, {Standard, true});
        const std::string url_padded = base64_avx2::encode(data, {UrlSafe, true});
        const std::string std_unpadded = base64_avx2::encode(data, {Standard, false});
        const std::string url_unpadded = base64_avx2::encode(data, {UrlSafe, false});
        EXPECT_EQ(std_padded, ref::encode(data, Standard, true));
        EXPECT_EQ(url_padded, ref::encode(data, UrlSafe, true));
        EXPECT_EQ(std_unpadded, ref::encode(data, Standard, false));
        EXPECT_EQ(url_unpadded, ref::encode(data, UrlSafe, false));
        // Full-quantum encodings are identical across alphabets unless bytes 62/63 occur.
        CHECK_DECODE_ALL(std_padded);
        CHECK_DECODE_ALL(std_unpadded);
        CHECK_DECODE_ALL(url_padded);
        CHECK_DECODE_ALL(url_unpadded);
    }
}
