// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

constexpr std::size_t kSizeMax = std::numeric_limits<std::size_t>::max();
constexpr std::size_t kQuarter = kSizeMax / 4;

} // namespace

// encoded_size and decoded_size_max are constexpr in the public header.
static_assert(base64_avx2::encoded_size(0, true) == 0);
static_assert(base64_avx2::encoded_size(0, false) == 0);
static_assert(base64_avx2::encoded_size(1, true) == 4);
static_assert(base64_avx2::encoded_size(1, false) == 2);
static_assert(base64_avx2::encoded_size(2, true) == 4);
static_assert(base64_avx2::encoded_size(2, false) == 3);
static_assert(base64_avx2::encoded_size(3, true) == 4);
static_assert(base64_avx2::encoded_size(3, false) == 4);
static_assert(base64_avx2::encoded_size(4, true) == 8);
static_assert(base64_avx2::encoded_size(4, false) == 6);
static_assert(base64_avx2::encoded_size(5, true) == 8);
static_assert(base64_avx2::encoded_size(5, false) == 7);
static_assert(base64_avx2::encoded_size(6, true) == 8);
static_assert(base64_avx2::encoded_size(6, false) == 8);
static_assert(base64_avx2::encoded_size(1000000, true) == 1333336);
static_assert(base64_avx2::encoded_size(1000000, false) == 1333334);
static_assert(base64_avx2::decoded_size_max(0) == 0);
static_assert(base64_avx2::decoded_size_max(1) == 0);
static_assert(base64_avx2::decoded_size_max(2) == 1);
static_assert(base64_avx2::decoded_size_max(3) == 2);
static_assert(base64_avx2::decoded_size_max(4) == 3);
static_assert(base64_avx2::decoded_size_max(5) == 3);
static_assert(base64_avx2::decoded_size_max(6) == 4);
static_assert(base64_avx2::decoded_size_max(7) == 5);
static_assert(base64_avx2::decoded_size_max(8) == 6);
static_assert(base64_avx2::decoded_size_max(1000000) == 750000);
static_assert(base64_avx2::npos == static_cast<std::size_t>(-1));

// Overflow saturates instead of wrapping. The boundary is exact for both
// 32-bit and 64-bit size_t: 4 * (SIZE_MAX / 4) == SIZE_MAX - 3.
static_assert(base64_avx2::encoded_size(kSizeMax, true) == kSizeMax);
static_assert(base64_avx2::encoded_size(kSizeMax, false) == kSizeMax);
static_assert(base64_avx2::encoded_size(kSizeMax - 1, true) == kSizeMax);
static_assert(base64_avx2::encoded_size(kSizeMax - 1, false) == kSizeMax);
static_assert(base64_avx2::encoded_size(kQuarter * 3, true) == kQuarter * 4);
static_assert(base64_avx2::encoded_size(kQuarter * 3, false) == kQuarter * 4);
static_assert(base64_avx2::encoded_size(kQuarter * 3 + 1, true) == kSizeMax);
static_assert(base64_avx2::encoded_size(kQuarter * 3 + 1, false) == kSizeMax - 1);
static_assert(base64_avx2::encoded_size(kQuarter * 3 + 2, true) == kSizeMax);
static_assert(base64_avx2::encoded_size(kQuarter * 3 + 2, false) == kSizeMax);
static_assert(base64_avx2::decoded_size_max(kSizeMax) == kQuarter * 3 + 2);
static_assert(base64_avx2::decoded_size_max(kSizeMax - 1) == kQuarter * 3 + 1);
static_assert(base64_avx2::decoded_size_max(kQuarter * 4) == kQuarter * 3);

TEST(SizeQueries, EncodedSizeFormula) {
    for (std::size_t size = 0; size <= 5000; ++size) {
        for (const bool padded : {true, false}) {
            const std::size_t expected = ref::encoded_size(size, padded);
            EXPECT_EQ(base64_avx2::encoded_size(size, padded), expected)
                << " size=" << size << " padded=" << (padded ? "true" : "false");
            if (size <= 1200) {
                const std::string data(size, static_cast<char>(size & 0xFF));
                EXPECT_EQ(base64_avx2::encode(data, {Standard, padded}).size(), expected)
                    << " size=" << size << " padded=" << (padded ? "true" : "false");
            }
        }
        // Padded output is always a multiple of four and larger or equal to unpadded.
        const std::size_t padded = base64_avx2::encoded_size(size, true);
        const std::size_t unpadded = base64_avx2::encoded_size(size, false);
        EXPECT_EQ(padded % 4, std::size_t{0}) << " size=" << size;
        EXPECT_LE(unpadded, padded) << " size=" << size;
        EXPECT_GE(padded, size) << " size=" << size;
    }
    // Large sizes where allocating the encoded string would be wasteful.
    const std::size_t large[] = {65535, 65536, 65537, 1u << 20, 1u << 24};
    for (const std::size_t size : large) {
        for (const bool padded : {true, false}) {
            EXPECT_EQ(base64_avx2::encoded_size(size, padded), ref::encoded_size(size, padded))
                << " size=" << size << " padded=" << (padded ? "true" : "false");
        }
    }
    if constexpr (sizeof(std::size_t) >= 8) {
        const std::size_t huge = std::size_t{1} << 40;
        EXPECT_EQ(base64_avx2::encoded_size(huge, true), ref::encoded_size(huge, true));
        EXPECT_EQ(base64_avx2::encoded_size(huge + 1, false), ref::encoded_size(huge + 1, false));
    }
}

TEST(SizeQueries, DecodedSizeMaxFormula) {
    for (std::size_t size = 0; size <= 5000; ++size) {
        EXPECT_EQ(base64_avx2::decoded_size_max(size), ref::decoded_size_max(size)) << " size=" << size;
    }
    const std::size_t large[] = {65535, 65536, 65537, 1u << 20, 1u << 24};
    for (const std::size_t size : large) {
        EXPECT_EQ(base64_avx2::decoded_size_max(size), ref::decoded_size_max(size)) << " size=" << size;
    }
    if constexpr (sizeof(std::size_t) >= 8) {
        const std::size_t huge = std::size_t{1} << 40;
        EXPECT_EQ(base64_avx2::decoded_size_max(huge), ref::decoded_size_max(huge));
        EXPECT_EQ(base64_avx2::decoded_size_max(huge + 1), ref::decoded_size_max(huge + 1));
        EXPECT_EQ(base64_avx2::decoded_size_max(huge + 2), ref::decoded_size_max(huge + 2));
        EXPECT_EQ(base64_avx2::decoded_size_max(huge + 3), ref::decoded_size_max(huge + 3));
    }
}

TEST(SizeQueries, DecodedSizeMaxIsTheLargestValidDecodedLength) {
    for (std::size_t n = 0; n <= 300; ++n) {
        const std::size_t maximum = base64_avx2::decoded_size_max(n);
        switch (n % 4) {
        case 0: {
            const std::string input = testhelp::repeat("A", n);
            const std::string decoded = base64_avx2::decode(input, {Standard, Required, true});
            EXPECT_EQ(decoded.size(), maximum) << " n=" << n;
            EXPECT_EQ(maximum, (n / 4) * 3) << " n=" << n;
            break;
        }
        case 2: {
            const std::string input = testhelp::repeat("A", n);
            const std::string decoded = base64_avx2::decode(input, {Standard, Optional, true});
            EXPECT_EQ(decoded.size(), maximum) << " n=" << n;
            EXPECT_EQ(maximum, (n / 4) * 3 + 1) << " n=" << n;
            EXPECT_EQ(base64_avx2::decode(input, {Standard, Omitted, true}).size(), maximum)
                << " n=" << n;
            break;
        }
        case 3: {
            const std::string input = testhelp::repeat("A", n);
            const std::string decoded = base64_avx2::decode(input, {Standard, Optional, true});
            EXPECT_EQ(decoded.size(), maximum) << " n=" << n;
            EXPECT_EQ(maximum, (n / 4) * 3 + 2) << " n=" << n;
            EXPECT_EQ(base64_avx2::decode(input, {Standard, Omitted, true}).size(), maximum)
                << " n=" << n;
            break;
        }
        case 1: {
            // No input of length n % 4 == 1 is valid under any padding policy.
            EXPECT_EQ(maximum, (n / 4) * 3) << " n=" << n;
            for (std::size_t trailing = 0; trailing <= 3 && trailing <= n; ++trailing) {
                const std::string candidate = testhelp::repeat("A", n - trailing) +
                                              testhelp::repeat("=", trailing);
                for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
                    for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
                        EXPECT_FALSE(base64_avx2::validate(candidate, {alphabet, padding, true}))
                            << " n=" << n << " input=" << testfw::describe(candidate);
                    }
                }
            }
            break;
        }
        }
    }
}

TEST(SizeQueries, DecodedSizeMaxBoundsEveryValidDecode) {
    // Encoded outputs of many lengths, all alphabets/policies, must never exceed
    // decoded_size_max(input.size()).
    for (std::size_t length = 0; length <= 200; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0xCC00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const std::size_t bound = base64_avx2::decoded_size_max(encoded.size());
                for (const base64_avx2::DecodePadding padding : testhelp::all_paddings()) {
                    for (const bool canonical : {true, false}) {
                        const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
                        if (base64_avx2::validate(encoded, options)) {
                            EXPECT_LE(base64_avx2::decode(encoded, options).size(), bound)
                                << " " << testhelp::decode_context(alphabet, padding, canonical)
                                << " encoded size=" << encoded.size();
                        }
                    }
                }
                // decoded_size_max always covers the encoder output modulo padding.
                EXPECT_GE(bound, data.size());
            }
        }
    }
    // A fully padded 64 KiB input has more slack than unpadded input of the same length.
    EXPECT_EQ(base64_avx2::decoded_size_max(4), std::size_t{3});
    EXPECT_EQ(base64_avx2::decoded_size_max(8), std::size_t{6});
    EXPECT_EQ(base64_avx2::decoded_size_max(65536), std::size_t{49152});
}
TEST(SizeQueries, OverflowSaturatesAtSizeMax) {
    EXPECT_EQ(base64_avx2::encoded_size(kSizeMax, true), kSizeMax);
    EXPECT_EQ(base64_avx2::encoded_size(kSizeMax, false), kSizeMax);
    EXPECT_EQ(base64_avx2::encoded_size(kSizeMax - 1, true), kSizeMax);
    EXPECT_EQ(base64_avx2::encoded_size(kSizeMax - 1, false), kSizeMax);

    const std::size_t lastExact = kQuarter * 3;
    EXPECT_EQ(base64_avx2::encoded_size(lastExact, true), kQuarter * 4);
    EXPECT_EQ(base64_avx2::encoded_size(lastExact, false), kQuarter * 4);
    EXPECT_EQ(base64_avx2::encoded_size(lastExact + 1, true), kSizeMax);
    EXPECT_EQ(base64_avx2::encoded_size(lastExact + 1, false), kSizeMax - 1);
    EXPECT_EQ(base64_avx2::encoded_size(lastExact + 2, true), kSizeMax);
    EXPECT_EQ(base64_avx2::encoded_size(lastExact + 2, false), kSizeMax);

    // Decoding shrinks its input, so decoded_size_max cannot overflow; the
    // upper bound still follows the same saturating contract defensively.
    EXPECT_EQ(base64_avx2::decoded_size_max(kSizeMax), kQuarter * 3 + 2);
    EXPECT_EQ(base64_avx2::decoded_size_max(kSizeMax - 1), kQuarter * 3 + 1);
    EXPECT_LE(base64_avx2::decoded_size_max(kSizeMax), kSizeMax);
}
