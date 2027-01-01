// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Compile-time contract checks for the v2 public API (AVX2-only, version 2.0.0).
//
// These static_asserts intentionally reference only the v2 surface. In
// particular active_backend() and the scalar/AUTO_AVX2 test macros no longer
// exist and are not referenced anywhere in the test suite.

#include "support/test_framework.hpp"

#include <base64_avx2.hpp>

#include <concepts>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

// Version macros were removed; the inline constants are the only source.
#if defined(BASE64_AVX2_VERSION_MAJOR) || defined(BASE64_AVX2_VERSION_MINOR) || \
    defined(BASE64_AVX2_VERSION_PATCH)
#  error "BASE64_AVX2_VERSION_* macros must not be defined by the public header"
#endif

// Version 2.0.0: inline constants and the version string agree.
static_assert(base64_avx2::version_major == 2);
static_assert(base64_avx2::version_minor == 0);
static_assert(base64_avx2::version_patch == 0);
static_assert(base64_avx2::version == std::string_view("2.0.0"));

// npos sentinel and basic enum/error shapes.
static_assert(base64_avx2::npos == static_cast<std::size_t>(-1));
static_assert(std::is_enum_v<base64_avx2::Alphabet>);
static_assert(std::is_enum_v<base64_avx2::DecodePadding>);
static_assert(std::is_enum_v<base64_avx2::ErrorCode>);
static_assert(!std::is_convertible_v<base64_avx2::Alphabet, int>);
static_assert(!std::is_convertible_v<base64_avx2::DecodePadding, int>);
static_assert(!std::is_convertible_v<base64_avx2::ErrorCode, int>);
static_assert(static_cast<int>(base64_avx2::ErrorCode::Ok) !=
              static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall));
static_assert(static_cast<int>(base64_avx2::ErrorCode::Ok) == 0);
static_assert(static_cast<int>(base64_avx2::ErrorCode::InvalidLength) == 1);
static_assert(static_cast<int>(base64_avx2::ErrorCode::InvalidCharacter) == 2);
static_assert(static_cast<int>(base64_avx2::ErrorCode::InvalidPadding) == 3);
static_assert(static_cast<int>(base64_avx2::ErrorCode::NonCanonical) == 4);
static_assert(static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall) == 5);
static_assert(static_cast<int>(base64_avx2::ErrorCode::InvalidAlphabet) == 6);

// Error derives from std::invalid_argument and exposes noexcept accessors.
static_assert(std::is_base_of_v<std::invalid_argument, base64_avx2::Error>);
static_assert(std::is_nothrow_destructible_v<base64_avx2::Error>);
static_assert(std::is_constructible_v<base64_avx2::Error, base64_avx2::ErrorCode, std::size_t, std::string>);
static_assert(std::is_same_v<decltype(std::declval<const base64_avx2::Error&>().code()),
                             base64_avx2::ErrorCode>);
static_assert(std::is_same_v<decltype(std::declval<const base64_avx2::Error&>().index()),
                             std::size_t>);
static_assert(noexcept(std::declval<const base64_avx2::Error&>().code()));
static_assert(noexcept(std::declval<const base64_avx2::Error&>().index()));

// Option structs remain aggregates with the documented defaults.
static_assert(std::is_aggregate_v<base64_avx2::EncodeOptions>);
static_assert(std::is_aggregate_v<base64_avx2::DecodeOptions>);
inline constexpr base64_avx2::EncodeOptions kDefaultEncodeOptions{};
static_assert(kDefaultEncodeOptions.alphabet == base64_avx2::Alphabet::Standard);
static_assert(kDefaultEncodeOptions.padded);
inline constexpr base64_avx2::DecodeOptions kDefaultDecodeOptions{};
static_assert(kDefaultDecodeOptions.alphabet == base64_avx2::Alphabet::Standard);
static_assert(kDefaultDecodeOptions.padding == base64_avx2::DecodePadding::Required);
static_assert(kDefaultDecodeOptions.canonical);

// Exact public function signatures (including noexcept where documented).
static_assert(std::is_same_v<decltype(&base64_avx2::encode),
                             std::string (*)(std::string_view, base64_avx2::EncodeOptions)>);
static_assert(std::is_same_v<decltype(&base64_avx2::encode_into),
                             std::size_t (*)(std::span<char>, std::string_view,
                                             base64_avx2::EncodeOptions)>);
static_assert(std::is_same_v<decltype(&base64_avx2::decode),
                             std::string (*)(std::string_view, base64_avx2::DecodeOptions)>);
static_assert(std::is_same_v<decltype(&base64_avx2::decode_into),
                             std::size_t (*)(std::span<char>, std::string_view,
                                             base64_avx2::DecodeOptions)>);
static_assert(std::is_same_v<decltype(&base64_avx2::validate),
                             bool (*)(std::string_view, base64_avx2::DecodeOptions) noexcept>);
static_assert(std::is_same_v<decltype(&base64_avx2::encoded_size),
                             std::size_t (*)(std::size_t, bool) noexcept>);
static_assert(std::is_same_v<decltype(&base64_avx2::decoded_size_max),
                             std::size_t (*)(std::size_t) noexcept>);
static_assert(noexcept(base64_avx2::validate(std::declval<std::string_view>())));
static_assert(noexcept(base64_avx2::encoded_size(std::size_t{0})));
static_assert(noexcept(base64_avx2::decoded_size_max(std::size_t{0})));

// Default arguments exist for options and the padded flag.
static_assert(std::is_same_v<decltype(base64_avx2::encode(std::string_view{})), std::string>);
static_assert(std::is_same_v<decltype(base64_avx2::decode(std::string_view{})), std::string>);
static_assert(std::is_same_v<decltype(base64_avx2::encode_into(std::span<char>{}, std::string_view{})),
                             std::size_t>);
static_assert(std::is_same_v<decltype(base64_avx2::decode_into(std::span<char>{}, std::string_view{})),
                             std::size_t>);
static_assert(std::is_same_v<decltype(base64_avx2::validate(std::string_view{})), bool>);

// Size helpers are constexpr, noexcept and exact at representative points.
static_assert(base64_avx2::encoded_size(0, true) == 0);
static_assert(base64_avx2::encoded_size(1, true) == 4);
static_assert(base64_avx2::encoded_size(1, false) == 2);
static_assert(base64_avx2::encoded_size(2, true) == 4);
static_assert(base64_avx2::encoded_size(2, false) == 3);
static_assert(base64_avx2::encoded_size(3, true) == 4);
static_assert(base64_avx2::encoded_size(3, false) == 4);
static_assert(base64_avx2::encoded_size(7, true) == 12);
static_assert(base64_avx2::encoded_size(7, false) == 10);
static_assert(base64_avx2::decoded_size_max(0) == 0);
static_assert(base64_avx2::decoded_size_max(1) == 0);
static_assert(base64_avx2::decoded_size_max(2) == 1);
static_assert(base64_avx2::decoded_size_max(3) == 2);
static_assert(base64_avx2::decoded_size_max(4) == 3);
static_assert(base64_avx2::decoded_size_max(11) == 8);

TEST(StaticContract, VersionAndErrorSurfaceAtRuntime) {
    EXPECT_EQ(base64_avx2::version_major, 2);
    EXPECT_EQ(base64_avx2::version_minor, 0);
    EXPECT_EQ(base64_avx2::version_patch, 0);
    EXPECT_EQ(base64_avx2::version, std::string_view("2.0.0"));
    EXPECT_EQ(base64_avx2::npos, static_cast<std::size_t>(-1));
    const base64_avx2::Error error(base64_avx2::ErrorCode::InvalidPadding, 3, "contract probe");
    EXPECT_EQ(static_cast<int>(error.code()), static_cast<int>(base64_avx2::ErrorCode::InvalidPadding));
    EXPECT_EQ(error.index(), std::size_t{3});
    EXPECT_EQ(std::string(error.what()), std::string("contract probe"));
}
