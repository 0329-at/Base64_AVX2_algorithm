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

namespace {

struct EncodeCase {
    base64_avx2::Alphabet alphabet;
    bool padded;
};

base64_avx2::DecodePadding matching_policy(bool padded) { return padded ? Required : Omitted; }

} // namespace

TEST(DecodeInto, ExactCapacityInsideGuardedBackingBuffer) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 23, 24, 25, 47, 48, 49, 100, 255, 256, 257, 1024};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0xE000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodePadding policy = matching_policy(padded);
                const base64_avx2::DecodeOptions options{alphabet, policy, true};
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);
                constexpr char guard = '\x7E';
                const std::size_t offset = 5;
                const std::size_t suffix = 13;
                std::string backing(data.size() + offset + suffix, guard);
                const std::size_t written = base64_avx2::decode_into(
                    std::span<char>(backing.data() + offset, data.size()), encoded, options);
                EXPECT_EQ(written, data.size()) << " " << ctx;
                EXPECT_EQ(backing.substr(offset, data.size()), data) << " " << ctx;
                EXPECT_EQ(backing.substr(0, offset), std::string(offset, guard)) << " " << ctx;
                EXPECT_EQ(backing.substr(offset + data.size()), std::string(suffix, guard))
                    << " " << ctx;
            }
        }
    }
}

TEST(DecodeInto, ExtraCapacitySentinelTail) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 24, 100, 1024};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0xE100u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
                for (const std::size_t extra : {std::size_t{1}, std::size_t{7}, std::size_t{32}}) {
                    constexpr char fill = '\xCD';
                    std::string buffer(data.size() + extra, fill);
                    const std::size_t written = base64_avx2::decode_into(
                        std::span<char>(buffer.data(), buffer.size()), encoded, options);
                    const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                            " length=" + std::to_string(length) +
                                            " extra=" + std::to_string(extra);
                    EXPECT_EQ(written, data.size()) << " " << ctx;
                    EXPECT_EQ(buffer.substr(0, data.size()), data) << " " << ctx;
                    EXPECT_EQ(buffer.substr(data.size()), std::string(extra, fill)) << " " << ctx;
                }
            }
        }
    }
}

TEST(DecodeInto, TooSmallLeavesOutputUntouched) {
    const std::size_t lengths[] = {1, 2, 3, 4, 5, 24, 100, 1024};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0xE200u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
                EXPECT_TRUE(base64_avx2::validate(encoded, options));
                const std::vector<std::size_t> capacities = {
                    std::size_t{0}, std::size_t{1}, data.size() / 2, data.size() - 1};
                for (const std::size_t capacity : capacities) {
                    if (capacity >= data.size()) continue;
                    constexpr char fill = '\xCD';
                    std::string buffer(capacity, fill);
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()),
                                                  encoded, options);
                    });
                    const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                            " length=" + std::to_string(length) +
                                            " capacity=" + std::to_string(capacity);
                    EXPECT_TRUE(report.threw) << " " << ctx;
                    EXPECT_TRUE(report.is_base64_error) << " " << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(OutputTooSmall)) << " " << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << " " << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos)
                            << " " << ctx << " what=" << testfw::describe(report.message);
                        EXPECT_NE(report.message.find(std::to_string(data.size())),
                                  std::string::npos)
                            << " " << ctx << " what=" << testfw::describe(report.message);
                    }
                    EXPECT_EQ(buffer, std::string(capacity, fill)) << " " << ctx;
                }
                // After the failed attempts a sufficiently large buffer succeeds.
                std::string buffer(data.size(), '\xEE');
                EXPECT_EQ(base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()),
                                              encoded, options),
                          data.size());
                EXPECT_EQ(buffer, data);
            }
        }
    }
}

TEST(DecodeInto, InputErrorsTakePrecedenceOverOutputTooSmall) {
    struct ErrorCase {
        std::string input;
        base64_avx2::Alphabet alphabet;
        base64_avx2::DecodePadding padding;
        bool canonical;
        base64_avx2::ErrorCode code;
        std::size_t index;
    };
    const ErrorCase cases[] = {
        {"Zg=", Standard, Required, true, InvalidLength, 3},
        {"Zg=", Standard, Optional, true, InvalidLength, 3},
        {"Zg=", Standard, Omitted, true, InvalidPadding, 2},
        {"AAAAA", Standard, Optional, true, InvalidLength, 5},
        {"AAAAA", Standard, Omitted, true, InvalidLength, 5},
        {"$AAA", Standard, Required, true, InvalidCharacter, 0},
        {"AAAA$AAA", Standard, Required, true, InvalidCharacter, 4},
        {"AAAA$AAA", UrlSafe, Optional, true, InvalidCharacter, 4},
        {"AAAA$AAA", Standard, Omitted, true, InvalidCharacter, 4},
        {"A=AA", Standard, Required, true, InvalidPadding, 1},
        {"====", Standard, Required, true, InvalidPadding, 0},
        {"Zg==", Standard, Omitted, true, InvalidPadding, 2},
        {"Zg==", Standard, Omitted, false, InvalidPadding, 2},
        {"AB==", Standard, Required, true, NonCanonical, 1},
        {"AAB=", Standard, Required, true, NonCanonical, 2},
        {"AAAAAB", Standard, Optional, true, NonCanonical, 5},
        {"AAAAAB==", UrlSafe, Required, true, NonCanonical, 5},
        {"B$==", Standard, Required, true, InvalidCharacter, 1},
    };
    for (const ErrorCase& item : cases) {
        const base64_avx2::DecodeOptions options{item.alphabet, item.padding, item.canonical};
        const std::string ctx = testhelp::decode_context(item.alphabet, item.padding,
                                                         item.canonical) +
                                " input=" + testfw::describe(item.input);
        const base64_avx2::DecodeOptions reference_options{item.alphabet, item.padding, item.canonical};
        EXPECT_FALSE(base64_avx2::validate(item.input, reference_options)) << ctx;
        const testhelp::DecodeCall decode_call = testhelp::call_decode(item.input, options);
        EXPECT_TRUE(decode_call.threw) << ctx;
        if (decode_call.threw) {
            EXPECT_TRUE(decode_call.is_base64_error) << ctx;
            EXPECT_EQ(static_cast<int>(decode_call.code), static_cast<int>(item.code)) << ctx;
            EXPECT_EQ(decode_call.index, item.index) << ctx;
        }
        // Try every capacity that could be "too small" if the input were valid:
        // the input error must always win and must be identical to decode().
        for (const std::size_t capacity : {std::size_t{0}, std::size_t{1}, std::size_t{2},
                                           std::size_t{3}, std::size_t{5}, std::size_t{64}}) {
            constexpr char fill = '\xCD';
            std::string buffer(capacity, fill);
            const testfw::ErrorReport report = testfw::capture_error([&]() {
                base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), item.input,
                                          options);
            });
            const std::string cap_ctx = ctx + " capacity=" + std::to_string(capacity);
            EXPECT_TRUE(report.threw) << cap_ctx;
            EXPECT_TRUE(report.is_base64_error) << cap_ctx;
            if (report.is_base64_error) {
                EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(item.code)) << cap_ctx;
                EXPECT_NE(static_cast<int>(report.code), static_cast<int>(OutputTooSmall))
                    << cap_ctx;
                EXPECT_EQ(report.index, item.index) << cap_ctx;
                EXPECT_FALSE(report.message.empty()) << cap_ctx;
            }
        }
    }
    // Contrast: the same buffer sizes on a valid input report OutputTooSmall, not an
    // input error, and index()==npos.
    for (const std::size_t capacity : {std::size_t{0}, std::size_t{1}, std::size_t{2}}) {
        std::string buffer(capacity, '\xCD');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(std::span<char>(buffer.data(), buffer.size()), "Zm9v",
                                      {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall));
            EXPECT_EQ(report.index, base64_avx2::npos);
        }
        EXPECT_EQ(buffer, std::string(capacity, '\xCD'));
    }
}

TEST(DecodeInto, ReturnValueMatchesDecodeForManyLengths) {
    for (std::size_t length = 0; length <= 100; ++length) {
        const std::string data = testhelp::pattern_bytes(length, 0xE300u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodeOptions options{alphabet, matching_policy(padded), true};
                const std::string decoded = base64_avx2::decode(encoded, options);
                std::string buffer(decoded.size(), '\xAA');
                const std::size_t written = base64_avx2::decode_into(
                    std::span<char>(buffer.data(), buffer.size()), encoded, options);
                EXPECT_EQ(written, decoded.size()) << " length=" << length;
                EXPECT_EQ(buffer, decoded) << " length=" << length;
                EXPECT_EQ(decoded, data) << " length=" << length;
            }
        }
    }
}

TEST(DecodeInto, BufferSizedByDecodedSizeMaxIsSufficient) {
    const std::string data = testhelp::pattern_bytes(1000, 0xE400u);
    for (const base64_avx2::Alphabet alphabet : testhelp::all_alphabets()) {
        for (const bool padded : {true, false}) {
            const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
            const std::size_t capacity = base64_avx2::decoded_size_max(encoded.size());
            EXPECT_GE(capacity, data.size());
            constexpr char fill = '\xCD';
            std::string buffer(capacity, fill);
            const std::size_t written = base64_avx2::decode_into(
                std::span<char>(buffer.data(), buffer.size()), encoded,
                {alphabet, matching_policy(padded), true});
            EXPECT_EQ(written, data.size());
            EXPECT_EQ(buffer.substr(0, data.size()), data);
            EXPECT_EQ(buffer.substr(data.size()), std::string(capacity - data.size(), fill));

            // One byte less than the actual decoded size must report OutputTooSmall.
            std::string too_small(data.size() - 1, fill);
            const testfw::ErrorReport report = testfw::capture_error([&]() {
                base64_avx2::decode_into(std::span<char>(too_small.data(), too_small.size()),
                                          encoded, {alphabet, matching_policy(padded), true});
            });
            EXPECT_TRUE(report.is_base64_error);
            if (report.is_base64_error) {
                EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall));
                EXPECT_EQ(report.index, base64_avx2::npos);
                EXPECT_NE(report.message.find("required"), std::string::npos);
            }
            EXPECT_EQ(too_small, std::string(data.size() - 1, fill));
        }
    }
}

TEST(DecodeInto, ErrorTypeAndHierarchy) {
    std::string small(2, 'x');
    const auto span = std::span<char>(small.data(), small.size());
    EXPECT_THROW_AS(base64_avx2::decode_into(span, "Zm9v"), base64_avx2::Error);
    EXPECT_THROW_AS(base64_avx2::decode_into(span, "Zm9v"), std::invalid_argument);
    bool caught = false;
    std::string message;
    try {
        base64_avx2::decode_into(span, "Zm9v");
    } catch (const std::invalid_argument& error) {
        caught = true;
        message = error.what();
    }
    EXPECT_TRUE(caught);
    EXPECT_FALSE(message.empty());
    EXPECT_EQ(small, std::string(2, 'x'));
}
