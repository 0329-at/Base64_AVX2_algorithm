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

struct RfcVector {
    std::string_view plain;
    std::string_view padded;
    std::string_view unpadded;
};

// RFC 4648 section 10 test vectors.
constexpr RfcVector kRfcVectors[] = {
    {"", "", ""},
    {"f", "Zg==", "Zg"},
    {"fo", "Zm8=", "Zm8"},
    {"foo", "Zm9v", "Zm9v"},
    {"foob", "Zm9vYg==", "Zm9vYg"},
    {"fooba", "Zm9vYmE=", "Zm9vYmE"},
    {"foobar", "Zm9vYmFy", "Zm9vYmFy"},
};

struct KnownEncoding {
    std::string plain;
    std::string standard;
    std::string urlsafe;
};

const char kStandardAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
const char kUrlSafeAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

} // namespace

TEST(EncodeVectors, Rfc4648PaddedStandard) {
    for (const RfcVector& vector : kRfcVectors) {
        const std::string out = base64_avx2::encode(vector.plain, base64_avx2::EncodeOptions{Standard, true});
        EXPECT_EQ(out, std::string(vector.padded)) << " input=" << testfw::describe(vector.plain);
        EXPECT_EQ(out.size(), base64_avx2::encoded_size(vector.plain.size(), true));
        EXPECT_EQ(base64_avx2::decode(vector.padded, base64_avx2::DecodeOptions{Standard, Required, true}),
                  std::string(vector.plain))
            << " input=" << testfw::describe(vector.plain);
    }
}

TEST(EncodeVectors, Rfc4648PaddedUrlSafe) {
    for (const RfcVector& vector : kRfcVectors) {
        const std::string out = base64_avx2::encode(vector.plain, base64_avx2::EncodeOptions{UrlSafe, true});
        EXPECT_EQ(out, std::string(vector.padded)) << " input=" << testfw::describe(vector.plain);
        EXPECT_EQ(base64_avx2::decode(vector.padded, base64_avx2::DecodeOptions{UrlSafe, Required, true}),
                  std::string(vector.plain))
            << " input=" << testfw::describe(vector.plain);
    }
}

TEST(EncodeVectors, Rfc4648UnpaddedBothAlphabets) {
    for (const RfcVector& vector : kRfcVectors) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            const std::string out =
                base64_avx2::encode(vector.plain, base64_avx2::EncodeOptions{alphabet, false});
            EXPECT_EQ(out, std::string(vector.unpadded))
                << " " << testhelp::encode_context(alphabet, false)
                << " input=" << testfw::describe(vector.plain);
            EXPECT_EQ(out.size(), base64_avx2::encoded_size(vector.plain.size(), false));
            EXPECT_EQ(base64_avx2::decode(vector.unpadded, base64_avx2::DecodeOptions{alphabet, Omitted, true}),
                      std::string(vector.plain))
                << " " << testhelp::encode_context(alphabet, false)
                << " input=" << testfw::describe(vector.plain);
            EXPECT_EQ(base64_avx2::decode(vector.unpadded, base64_avx2::DecodeOptions{alphabet, Optional, true}),
                      std::string(vector.plain));
        }
    }
}

TEST(EncodeVectors, Rfc4648DecodeMatrix) {
    for (const RfcVector& vector : kRfcVectors) {
        const std::string_view forms[] = {vector.padded, vector.unpadded};
        for (const std::string_view encoded : forms) {
            CHECK_DECODE_ALL(encoded);
            for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
                    for (const bool canonical : {true, false}) {
                        const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
                        const bool expected_valid =
                            ref::is_valid(encoded, alphabet, padding, canonical);
                        const std::string expected = ref::decode(encoded, alphabet, padding, canonical).output;
                        EXPECT_EQ(base64_avx2::validate(encoded, options), expected_valid)
                            << " " << testhelp::decode_context(alphabet, padding, canonical)
                            << " input=" << testfw::describe(encoded);
                        if (expected_valid) {
                            EXPECT_EQ(base64_avx2::decode(encoded, options), expected)
                                << " " << testhelp::decode_context(alphabet, padding, canonical)
                                << " input=" << testfw::describe(encoded);
                            EXPECT_EQ(expected, std::string(vector.plain));
                        }
                    }
                }
            }
        }
    }
}

TEST(EncodeVectors, KnownBytePatternsAcrossAlphabets) {
    const KnownEncoding cases[] = {
        {"", "", ""},
        {testhelp::bytes({0x00}), "AA==", "AA=="},
        {testhelp::bytes({0x00, 0x00}), "AAA=", "AAA="},
        {testhelp::bytes({0x00, 0x00, 0x00}), "AAAA", "AAAA"},
        {testhelp::bytes({0x01, 0x02, 0x03}), "AQID", "AQID"},
        {testhelp::bytes({0xFB, 0xEF, 0xBE}), "++++", "----"},
        {testhelp::bytes({0xFF, 0xFF, 0xFE}), "///+", "___-"},
        {testhelp::bytes({0xFF, 0xFF, 0xFF}), "////", "____"},
        {testhelp::bytes({0xFB}), "+w==", "-w=="},
        {testhelp::bytes({0xFF}), "/w==", "_w=="},
        {testhelp::bytes({0xFB, 0xEF}), "++8=", "--8="},
        {testhelp::bytes({0xFF, 0xFF}), "//8=", "__8="},
        {testhelp::bytes({0x41, 0x00, 0x42}), "QQBC", "QQBC"},
        {testhelp::bytes({0x41, 0x00}), "QQA=", "QQA="},
        {testhelp::bytes({0x41, 0x42, 0x00}), "QUIA", "QUIA"},
        {"hello", "aGVsbG8=", "aGVsbG8="},
        {"Hello, World!", "SGVsbG8sIFdvcmxkIQ==", "SGVsbG8sIFdvcmxkIQ=="},
    };
    for (const KnownEncoding& entry : cases) {
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            const std::string& expected = alphabet == Standard ? entry.standard : entry.urlsafe;
            EXPECT_EQ(base64_avx2::encode(entry.plain, base64_avx2::EncodeOptions{alphabet, true}), expected)
                << " " << testhelp::encode_context(alphabet, true)
                << " input=" << testfw::describe(entry.plain);
            std::string unpadded = expected;
            while (!unpadded.empty() && unpadded.back() == '=') unpadded.pop_back();
            EXPECT_EQ(base64_avx2::encode(entry.plain, base64_avx2::EncodeOptions{alphabet, false}), unpadded)
                << " " << testhelp::encode_context(alphabet, false)
                << " input=" << testfw::describe(entry.plain);
            CHECK_ENCODE_CTX(entry.plain, alphabet, true, "known vector");
            CHECK_ENCODE_CTX(entry.plain, alphabet, false, "known vector");
            CHECK_DECODE_CTX(expected, alphabet, Required, true, "known vector");
            CHECK_DECODE_CTX(unpadded, alphabet, Omitted, true, "known vector");
            CHECK_DECODE_CTX(unpadded, alphabet, Optional, true, "known vector");
            if (!expected.empty()) {
                CHECK_DECODE_ALL(expected);
                CHECK_DECODE_ALL(unpadded);
            }
        }
    }
}

TEST(EncodeVectors, All256ByteValues) {
    std::string data(256, '\0');
    for (std::size_t i = 0; i < data.size(); ++i) {
        data[i] = static_cast<char>(static_cast<unsigned char>(i));
    }
    CHECK_ENCODE_ALL(data);
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        for (const bool padded : {true, false}) {
            const std::string encoded =
                base64_avx2::encode(data, base64_avx2::EncodeOptions{alphabet, padded});
            EXPECT_EQ(encoded, ref::encode(data, alphabet, padded));
            CHECK_DECODE_CTX(encoded, alphabet, padded ? Required : Omitted, true,
                             "roundtrip of 0..255 bytes");
            CHECK_DECODE_CTX(encoded, alphabet, Optional, true, "roundtrip of 0..255 bytes");
            CHECK_DECODE_CTX(encoded, alphabet, Omitted, true, "0..255 bytes, omitted policy");
            const base64_avx2::DecodeOptions decode_options{alphabet,
                                                       padded ? Required : Omitted, true};
            EXPECT_EQ(base64_avx2::decode(encoded, decode_options), data);
        }
    }
    // Every single byte value on its own.
    for (std::size_t value = 0; value < 256; ++value) {
        const std::string single(1, static_cast<char>(static_cast<unsigned char>(value)));
        CHECK_ENCODE_CTX(single, Standard, true, "single byte");
        CHECK_ENCODE_CTX(single, UrlSafe, false, "single byte");
        const std::string encoded = base64_avx2::encode(single);
        EXPECT_EQ(base64_avx2::decode(encoded), single) << " byte=" << value;
        EXPECT_EQ(encoded, ref::encode(single, Standard, true)) << " byte=" << value;
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            const std::string url_encoded =
                base64_avx2::encode(single, base64_avx2::EncodeOptions{alphabet, true});
            EXPECT_EQ(url_encoded, ref::encode(single, alphabet, true)) << " byte=" << value;
            EXPECT_EQ(base64_avx2::decode(url_encoded, base64_avx2::DecodeOptions{alphabet, Required, true}),
                      single)
                << " " << testhelp::encode_context(alphabet, true) << " byte=" << value;
        }
    }
}

TEST(EncodeVectors, EmbeddedNul) {
    const std::string a_nul_b = testhelp::bytes({0x41, 0x00, 0x42});
    const std::string a_nul = testhelp::bytes({0x41, 0x00});
    const std::string ab_nul = testhelp::bytes({0x41, 0x42, 0x00});
    const std::string nul1 = testhelp::bytes({0x00});
    const std::string nul2 = testhelp::bytes({0x00, 0x00});
    const std::string nul3 = testhelp::bytes({0x00, 0x00, 0x00});

    EXPECT_EQ(base64_avx2::encode(a_nul_b), std::string("QQBC"));
    EXPECT_EQ(base64_avx2::encode(a_nul), std::string("QQA="));
    EXPECT_EQ(base64_avx2::encode(ab_nul), std::string("QUIA"));
    EXPECT_EQ(base64_avx2::encode(nul1), std::string("AA=="));
    EXPECT_EQ(base64_avx2::encode(nul2), std::string("AAA="));
    EXPECT_EQ(base64_avx2::encode(nul3), std::string("AAAA"));

    for (const std::string& value : {a_nul_b, a_nul, ab_nul, nul1, nul2, nul3}) {
        CHECK_ENCODE_ALL(value);
        const std::string encoded = base64_avx2::encode(value);
        CHECK_DECODE_ALL(encoded);
        const std::string decoded = base64_avx2::decode(encoded);
        EXPECT_EQ(decoded.size(), value.size());
        EXPECT_EQ(decoded, value);
    }

    // Embedded NULs in the decoded input are invalid characters, and the error
    // offset is the byte offset (not a C-string truncation point).
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x41, 0x41, 0x00, 0x41}), Standard, Required, true,
                          InvalidCharacter, 2);
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x00, 0x41, 0x41, 0x41}), Standard, Required, true,
                          InvalidCharacter, 0);
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x41, 0x41, 0x41, 0x00}), Standard, Required, true,
                          InvalidCharacter, 3);
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x41, 0x41, 0x00, 0x3D}), Standard, Required, true,
                          InvalidCharacter, 2);
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x41, 0x41, 0x3D, 0x00}), Standard, Required, true,
                          InvalidPadding, 2);
    EXPECT_ERROR_EXPLICIT(testhelp::bytes({0x41, 0x41, 0x3D, 0x3D, 0x00}), Standard, Required, true,
                          InvalidLength, 5);
    CHECK_DECODE_ALL(testhelp::bytes({0x41, 0x41, 0x00, 0x3D}));
    CHECK_DECODE_ALL(testhelp::bytes({0x41, 0x41, 0x41, 0x00}));
    CHECK_DECODE_ALL(testhelp::bytes({0x41, 0x41, 0x3D, 0x3D, 0x00}));
}

TEST(EncodeVectors, EveryAlphabetCharacterMapsToItsValue) {
    // Build a 48-byte input whose 64 six-bit groups are 0, 1, ..., 63.
    std::string packed;
    packed.reserve(48);
    for (unsigned value = 0; value < 64; value += 4) {
        const unsigned v0 = value;
        const unsigned v1 = value + 1;
        const unsigned v2 = value + 2;
        const unsigned v3 = value + 3;
        packed.push_back(static_cast<char>((v0 << 2) | (v1 >> 4)));
        packed.push_back(static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2)));
        packed.push_back(static_cast<char>(((v2 & 0x03) << 6) | v3));
    }
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        const std::string alphabet_text =
            alphabet == Standard ? std::string(kStandardAlphabet) : std::string(kUrlSafeAlphabet);
        EXPECT_EQ(alphabet_text.size(), std::size_t{64});
        EXPECT_EQ(base64_avx2::encode(packed, base64_avx2::EncodeOptions{alphabet, true}), alphabet_text);
        EXPECT_EQ(base64_avx2::encode(packed, base64_avx2::EncodeOptions{alphabet, false}), alphabet_text);
        const base64_avx2::DecodeOptions options{alphabet, Required, true};
        EXPECT_EQ(base64_avx2::decode(alphabet_text, options), packed);
        CHECK_ENCODE_ALL(packed);
        CHECK_DECODE_ALL(alphabet_text);
    }
    // Every non-alphabet ASCII character in the 32..126 range that is not part
    // of either alphabet must be rejected at the exact offset.
    for (int byte = 0x20; byte < 0x7F; ++byte) {
        const char ch = static_cast<char>(byte);
        if (std::string_view(kStandardAlphabet).find(ch) != std::string_view::npos) continue;
        if (std::string_view(kUrlSafeAlphabet).find(ch) != std::string_view::npos) continue;
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            std::string text = "AAAA";
            text[1] = ch;
            if (ch == '=') {
                EXPECT_ERROR_EXPLICIT(text, alphabet, Required, true, InvalidPadding, 1);
            } else {
                EXPECT_ERROR_EXPLICIT(text, alphabet, Required, true, InvalidCharacter, 1);
            }
        }
    }
}
