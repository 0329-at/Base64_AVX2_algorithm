// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Compile-time evaluation coverage for the constexpr buffer API.

#include "support/test_framework.hpp"

#include <base64_avx2.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace {

struct EncodedText {
    std::array<char, 64> data{};
    std::size_t size = 0;
};

struct DecodedBytes {
    std::array<char, 64> data{};
    std::size_t size = 0;
};

constexpr EncodedText ct_encode(std::string_view input,
                                base64_avx2::EncodeOptions options = {}) {
    EncodedText result;
    result.size = base64_avx2::encode_into(result.data, input, options);
    return result;
}

constexpr DecodedBytes ct_decode(std::string_view input,
                                 base64_avx2::DecodeOptions options = {}) {
    DecodedBytes result;
    result.size = base64_avx2::decode_into(result.data, input, options);
    return result;
}

constexpr bool equals_text(const EncodedText& result, std::string_view expected) {
    if (result.size != expected.size()) return false;
    for (std::size_t i = 0; i < result.size; ++i) {
        if (result.data[i] != expected[i]) return false;
    }
    return true;
}

constexpr bool equals_bytes(const DecodedBytes& result, std::string_view expected) {
    if (result.size != expected.size()) return false;
    for (std::size_t i = 0; i < result.size; ++i) {
        if (result.data[i] != expected[i]) return false;
    }
    return true;
}

inline constexpr base64_avx2::DecodeOptions kRequired{};
inline constexpr base64_avx2::DecodeOptions kOptional{
    base64_avx2::Alphabet::Standard, base64_avx2::DecodePadding::Optional, true};
inline constexpr base64_avx2::DecodeOptions kOmitted{
    base64_avx2::Alphabet::Standard, base64_avx2::DecodePadding::Omitted, true};
inline constexpr base64_avx2::DecodeOptions kUrlSafeRequired{
    base64_avx2::Alphabet::UrlSafe, base64_avx2::DecodePadding::Required, true};
inline constexpr base64_avx2::DecodeOptions kNonCanonical{
    base64_avx2::Alphabet::Standard, base64_avx2::DecodePadding::Required, false};

inline constexpr std::array<char, 3> kRawBytes{
    static_cast<char>(0xFB), static_cast<char>(0xEF), static_cast<char>(0xBE)};

// Encode into std::array at compile time.
constexpr EncodedText kHelloEncoded = ct_encode("hello");
static_assert(equals_text(kHelloEncoded, "aGVsbG8="));
static_assert(equals_text(ct_encode("A"), "QQ=="));
static_assert(equals_text(ct_encode("A", {base64_avx2::Alphabet::Standard, false}), "QQ"));
static_assert(equals_text(ct_encode("AB"), "QUI="));
static_assert(equals_text(ct_encode("AB", {base64_avx2::Alphabet::Standard, false}), "QUI"));
static_assert(equals_text(ct_encode("ABC"), "QUJD"));
static_assert(ct_encode("").size == 0);
static_assert(equals_text(ct_encode(std::string_view(kRawBytes.data(), kRawBytes.size()),
                                    {base64_avx2::Alphabet::UrlSafe, true}),
                          "----"));

// Decode into std::array at compile time.
constexpr DecodedBytes kHelloDecoded = ct_decode("aGVsbG8=");
static_assert(equals_bytes(kHelloDecoded, "hello"));
static_assert(equals_bytes(ct_decode("aGVsbG8", kOmitted), "hello"));
static_assert(equals_bytes(ct_decode("aGVsbG8", kOptional), "hello"));
static_assert(equals_bytes(ct_decode("QUJD"), "ABC"));
static_assert(equals_bytes(ct_decode("AA=="), std::string_view("\0", 1)));
static_assert(equals_bytes(ct_decode("AAA="), std::string_view("\0\0", 2)));
static_assert(equals_bytes(ct_decode("----", kUrlSafeRequired),
                           std::string_view(kRawBytes.data(), kRawBytes.size())));
static_assert(ct_decode("").size == 0);

// Unified constexpr/runtime string-returning API.
static_assert(base64_avx2::encode("hello").size() == 8);
static_assert(base64_avx2::encode("hello")[0] == 'a' && base64_avx2::encode("hello")[7] == '=');
static_assert(base64_avx2::decode("aGVsbG8=").size() == 5);
static_assert(base64_avx2::decode("aGVsbG8=")[0] == 'h' && base64_avx2::decode("aGVsbG8=")[4] == 'o');
static_assert(base64_avx2::encode("A", {base64_avx2::Alphabet::Standard, false}).size() == 2);
static_assert(base64_avx2::decode("aGVsbG8", kOmitted).size() == 5);
static_assert(base64_avx2::decode("----", kUrlSafeRequired).size() == 3);
static_assert(base64_avx2::encode("").empty());
static_assert(base64_avx2::decode("").empty());

constexpr auto kRuntimeParityEncoded = [] {
    const std::string encoded = base64_avx2::encode("hello");
    std::array<char, 8> out{};
    for (std::size_t i = 0; i < encoded.size() && i < out.size(); ++i) out[i] = encoded[i];
    return out;
}();
static_assert(kRuntimeParityEncoded[0] == 'a' && kRuntimeParityEncoded[7] == '=');

// Padding policies and canonical trailing bits in constant expressions.
static_assert(base64_avx2::validate(""));
static_assert(base64_avx2::validate("AAAA", kRequired));
static_assert(base64_avx2::validate("AAAA", kOptional));
static_assert(base64_avx2::validate("AAAA", kOmitted));
static_assert(base64_avx2::validate("Zg==", kRequired));
static_assert(base64_avx2::validate("Zg==", kOptional));
static_assert(!base64_avx2::validate("Zg==", kOmitted));
static_assert(!base64_avx2::validate("Zg", kRequired));
static_assert(base64_avx2::validate("Zg", kOptional));
static_assert(base64_avx2::validate("Zg", kOmitted));
static_assert(!base64_avx2::validate("Zg=", kRequired));
static_assert(!base64_avx2::validate("Zg=", kOptional));
static_assert(!base64_avx2::validate("Zg=", kOmitted));
static_assert(!base64_avx2::validate("Zg===", kRequired));
static_assert(!base64_avx2::validate("====", kRequired));
static_assert(!base64_avx2::validate("A=AA", kOmitted));
static_assert(!base64_avx2::validate("AAAA====", kRequired));
static_assert(!base64_avx2::validate("YWJ!", kRequired));
static_assert(!base64_avx2::validate("A$==", kRequired));
static_assert(!base64_avx2::validate("AB==", kRequired));
static_assert(base64_avx2::validate("AB==", kNonCanonical));
static_assert(!base64_avx2::validate("++++", kUrlSafeRequired));
static_assert(base64_avx2::validate("----", kUrlSafeRequired));
static_assert(base64_avx2::validate("A", {base64_avx2::Alphabet::Standard,
                                          base64_avx2::DecodePadding::Omitted, true}) == false);
static_assert(base64_avx2::validate("AAAA", {base64_avx2::Alphabet::Standard,
                                             static_cast<base64_avx2::DecodePadding>(7), true}) == false);
static_assert(base64_avx2::validate("", {base64_avx2::Alphabet::Standard,
                                         static_cast<base64_avx2::DecodePadding>(7), true}) == true);

} // namespace

TEST(ConstexprApi, CompileTimeValuesMatchRuntimeEntryPoints) {
    EXPECT_EQ(std::string(kHelloEncoded.data.data(), kHelloEncoded.size),
              base64_avx2::encode("hello"));
    EXPECT_EQ(base64_avx2::encode("hello"), std::string("aGVsbG8="));
    EXPECT_EQ(base64_avx2::decode("aGVsbG8="), std::string("hello"));
    EXPECT_EQ(std::string(kHelloDecoded.data.data(), kHelloDecoded.size),
              base64_avx2::decode("aGVsbG8="));
    EXPECT_TRUE(base64_avx2::validate("aGVsbG8="));
    EXPECT_TRUE(base64_avx2::validate("aGVsbG8", kOmitted));
    EXPECT_FALSE(base64_avx2::validate("aGVsbG8", kRequired));

    // Runtime calls also accept std::array directly via std::span conversion.
    std::array<char, 16> output{};
    const std::size_t written = base64_avx2::decode_into(output, "aGVsbG8=");
    EXPECT_EQ(written, std::size_t{5});
    EXPECT_EQ(std::string(output.data(), written), std::string("hello"));

    std::array<char, 8> encoded{};
    const std::size_t encoded_written = base64_avx2::encode_into(encoded, "hello");
    EXPECT_EQ(encoded_written, std::size_t{8});
    EXPECT_EQ(std::string(encoded.data(), encoded_written), std::string("aGVsbG8="));
}
