// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

TEST(EncodeInto, ExactCapacityInsideGuardedBackingBuffer) {
    const std::vector<std::size_t> lengths = {0, 1, 2, 3, 4, 5, 6, 7, 8, 23, 24, 25, 31, 32, 33,
                                              47, 48, 49, 100, 255, 256, 257, 1024};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                EXPECT_EQ(required, expected.size());

                constexpr char guard = '\x7E';
                const std::size_t offset = 4;
                const std::size_t suffix = 19;
                std::string backing(required + offset + suffix, guard);
                const std::size_t written = base64_avx2::encode_into(
                    std::span<char>(backing.data() + offset, required), data, options);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);
                EXPECT_EQ(written, required) << " " << ctx;
                EXPECT_EQ(backing.substr(offset, required), expected) << " " << ctx;
                EXPECT_EQ(backing.substr(0, offset), std::string(offset, guard)) << " " << ctx;
                EXPECT_EQ(backing.substr(offset + required), std::string(suffix, guard)) << " " << ctx;
            }
        }
    }
}

TEST(EncodeInto, ExtraCapacityKeepsTailUntouched) {
    for (std::size_t length = 0; length <= 40; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0x7000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::string expected = ref::encode(data, alphabet, padded);
                for (const std::size_t extra : {std::size_t{1}, std::size_t{7}, std::size_t{32}}) {
                    constexpr char fill = '\xAB';
                    std::string buffer(expected.size() + extra, fill);
                    const std::size_t written =
                        base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), data, options);
                    EXPECT_EQ(written, expected.size());
                    EXPECT_EQ(buffer.substr(0, expected.size()), expected);
                    EXPECT_EQ(buffer.substr(expected.size()), std::string(extra, fill));
                }
            }
        }
    }
}

TEST(EncodeInto, TooSmallWritesNothing) {
    for (std::size_t length = 0; length <= 24; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0x8000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                if (required == 0) continue;
                for (std::size_t capacity = 0; capacity < required; ++capacity) {
                    constexpr char fill = '\x5A';
                    std::string buffer(capacity, fill);
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), data,
                                                  options);
                    });
                    const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                            " length=" + std::to_string(length) +
                                            " capacity=" + std::to_string(capacity);
                    EXPECT_TRUE(report.threw) << " " << ctx;
                    EXPECT_TRUE(report.is_base64_error) << " " << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall))
                            << " " << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << " " << ctx;
                        EXPECT_FALSE(report.message.empty()) << " " << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos)
                            << " " << ctx << " what=" << testfw::describe(report.message);
                    }
                    EXPECT_EQ(buffer, std::string(capacity, fill)) << " " << ctx;
                }
            }
        }
    }
}

TEST(EncodeInto, EmptyInputNeedsNoCapacity) {
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const bool padded : {true, false}) {
            const base64_avx2::EncodeOptions options{alphabet, padded};
            EXPECT_EQ(base64_avx2::encoded_size(0, padded), std::size_t{0});
            EXPECT_EQ(base64_avx2::encode_into(std::span<char>(), std::string_view(), options),
                      std::size_t{0});

            constexpr char fill = '\xCC';
            std::string buffer(5, fill);
            const std::size_t written = base64_avx2::encode_into(
                std::span<char>(buffer.data(), buffer.size()), std::string_view(), options);
            EXPECT_EQ(written, std::size_t{0});
            EXPECT_EQ(buffer, std::string(5, fill));

            // A zero-length span over non-null storage also succeeds without writing.
            std::string one(1, fill);
            const std::size_t zero_written = base64_avx2::encode_into(
                std::span<char>(one.data(), 0), std::string_view(), options);
            EXPECT_EQ(zero_written, std::size_t{0});
            EXPECT_EQ(one, std::string(1, fill));
        }
    }
}

TEST(EncodeInto, LargeInputExactAndTooSmall) {
    const std::string data = testhelp::pattern_bytes(4096, 0xABCDu);
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const bool padded : {true, false}) {
            const base64_avx2::EncodeOptions options{alphabet, padded};
            const std::string expected = ref::encode(data, alphabet, padded);
            std::string buffer(expected.size(), '\x11');
            const std::size_t written =
                base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), data, options);
            EXPECT_EQ(written, expected.size());
            EXPECT_EQ(buffer, expected);

            std::string too_small(expected.size() - 1, '\x22');
            const testfw::ErrorReport report = testfw::capture_error([&]() {
                base64_avx2::encode_into(std::span<char>(too_small.data(), too_small.size()), data,
                                          options);
            });
            EXPECT_TRUE(report.threw);
            EXPECT_TRUE(report.is_base64_error);
            if (report.is_base64_error) {
                EXPECT_EQ(static_cast<int>(report.code),
                          static_cast<int>(base64_avx2::ErrorCode::OutputTooSmall));
                EXPECT_EQ(report.index, base64_avx2::npos);
                EXPECT_NE(report.message.find("required"), std::string::npos);
            }
            EXPECT_EQ(too_small, std::string(expected.size() - 1, '\x22'));
        }
    }
}

TEST(EncodeInto, ErrorTypeAndHierarchy) {
    std::string small(1, 'x');
    const auto span = std::span<char>(small.data(), small.size());
    EXPECT_THROW_AS(base64_avx2::encode_into(span, "hello"), base64_avx2::Error);
    EXPECT_THROW_AS(base64_avx2::encode_into(span, "hello"), std::invalid_argument);
    bool caught = false;
    std::string message;
    try {
        base64_avx2::encode_into(span, "hello");
    } catch (const std::invalid_argument& error) {
        caught = true;
        message = error.what();
    }
    EXPECT_TRUE(caught);
    EXPECT_FALSE(message.empty());
    EXPECT_EQ(small, std::string(1, 'x'));
}
