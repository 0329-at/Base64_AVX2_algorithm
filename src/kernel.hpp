// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#pragma once

// AVX2 is a hard requirement for every library translation unit. Keep this
// check before any #include so a missing flag fails immediately, without
// depending on include paths or standard-library headers.
#if !defined(__AVX2__)
#  error "base64-avx2 requires AVX2 code generation: compile with -mavx2 (GCC/Clang) or /arch:AVX2 (MSVC)."
#endif

#include <base64_avx2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace base64_avx2::detail {

struct DecodeResult {
    std::size_t written = 0;
    std::size_t required = 0;
    std::size_t error_index = 0;
    ErrorCode error = ErrorCode::Ok;

    [[nodiscard]] constexpr bool ok() const noexcept { return error == ErrorCode::Ok; }
};

struct DecodePlan {
    std::size_t data_len = 0;
    std::size_t output_size = 0;
    std::size_t error_index = 0;
    ErrorCode error = ErrorCode::Ok;

    [[nodiscard]] constexpr bool ok() const noexcept { return error == ErrorCode::Ok; }
};

[[nodiscard]] inline constexpr DecodePlan make_decode_plan(std::string_view input,
                                                              DecodePadding padding) noexcept {
    DecodePlan plan{};
    const std::size_t n = input.size();
    if (n == 0) return plan;

    std::size_t trailing = 0;
    for (std::size_t i = n; i > 0 && input[i - 1] == '='; --i) {
        ++trailing;
    }

    auto fail = [&](ErrorCode code, std::size_t index) noexcept {
        DecodePlan bad{};
        bad.error = code;
        bad.error_index = index;
        return bad;
    };

    switch (padding) {
    case DecodePadding::Required:
        if (n % 4 != 0) return fail(ErrorCode::InvalidLength, n);
        if (trailing > 2) return fail(ErrorCode::InvalidPadding, n - trailing);
        plan.data_len = n - trailing;
        break;

    case DecodePadding::Omitted:
        // Any '=' is rejected during decoding as InvalidPadding at its exact offset.
        // That keeps the first offending byte in input order as the reported error.
        if (n % 4 == 1) return fail(ErrorCode::InvalidLength, n);
        plan.data_len = n;
        break;

    case DecodePadding::Optional:
        if (trailing > 0) {
            if (n % 4 != 0) return fail(ErrorCode::InvalidLength, n);
            if (trailing > 2) return fail(ErrorCode::InvalidPadding, n - trailing);
            plan.data_len = n - trailing;
        } else {
            if (n % 4 == 1) return fail(ErrorCode::InvalidLength, n);
            plan.data_len = n;
        }
        break;

    default:
        // Out-of-range enum values violate the API precondition. Reject them
        // instead of silently treating non-empty input as empty.
        return fail(ErrorCode::InvalidLength, n);
    }

    const std::size_t rem = plan.data_len % 4;
    if (rem == 1) {
        // Defensive: none of the branches above should produce this remainder.
        return fail(ErrorCode::InvalidLength, n);
    }
    plan.output_size = decoded_size_max(plan.data_len);
    return plan;
}

[[nodiscard]] inline constexpr bool is_valid_alphabet(Alphabet alphabet) noexcept {
    return alphabet == Alphabet::Standard || alphabet == Alphabet::UrlSafe;
}

[[nodiscard]] constexpr std::array<std::int8_t, 256> make_decode_table(char c62,
                                                                       char c63) noexcept {
    std::array<std::int8_t, 256> table{};
    table.fill(-1);
    for (int i = 0; i < 26; ++i) {
        table[static_cast<unsigned char>('A' + i)] = static_cast<std::int8_t>(i);
        table[static_cast<unsigned char>('a' + i)] = static_cast<std::int8_t>(26 + i);
    }
    for (int i = 0; i < 10; ++i) {
        table[static_cast<unsigned char>('0' + i)] = static_cast<std::int8_t>(52 + i);
    }
    table[static_cast<unsigned char>(c62)] = 62;
    table[static_cast<unsigned char>(c63)] = 63;
    return table;
}

inline constexpr std::array<std::int8_t, 256> kStdDecodeTable = make_decode_table('+', '/');
inline constexpr std::array<std::int8_t, 256> kUrlDecodeTable = make_decode_table('-', '_');

[[nodiscard]] inline constexpr const std::int8_t* decode_table(Alphabet alphabet) noexcept {
    return alphabet == Alphabet::Standard ? kStdDecodeTable.data() : kUrlDecodeTable.data();
}

inline constexpr char kStdEncodeTable[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
inline constexpr char kUrlEncodeTable[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

[[nodiscard]] inline constexpr const char* encode_table(Alphabet alphabet) noexcept {
    return alphabet == Alphabet::Standard ? kStdEncodeTable : kUrlEncodeTable;
}

[[nodiscard]] inline constexpr ErrorCode classify_invalid_byte(unsigned char byte) noexcept {
    return byte == static_cast<unsigned char>('=') ? ErrorCode::InvalidPadding
                                                     : ErrorCode::InvalidCharacter;
}

// Scalar suffix used by the decoder after its vector loops. `pos` is always a
// multiple of 4; it is the number of payload characters already consumed. The
// output offset is therefore pos / 4 * 3.
template <bool Write>
[[nodiscard]] inline constexpr DecodeResult decode_tail([[maybe_unused]] char* output,
                                                         std::size_t pos,
                                                         std::string_view input,
                                                         const DecodePlan& plan,
                                                         const DecodeOptions& options) noexcept {
    const std::int8_t* const table = decode_table(options.alphabet);
    std::size_t out_pos = (pos / 4) * 3;
    const std::size_t data_len = plan.data_len;

    auto fail = [&](ErrorCode code, std::size_t index) noexcept {
        DecodeResult result{};
        result.written = out_pos;
        result.required = plan.output_size;
        result.error_index = index;
        result.error = code;
        return result;
    };

    auto byte_at = [&](std::size_t index) noexcept -> unsigned char {
        return static_cast<unsigned char>(input[index]);
    };
    auto lookup = [&](std::size_t index) noexcept -> int {
        return table[byte_at(index)];
    };

    while (pos + 4 <= data_len) {
        const int v0 = lookup(pos);
        if (v0 < 0) return fail(classify_invalid_byte(byte_at(pos)), pos);
        const int v1 = lookup(pos + 1);
        if (v1 < 0) return fail(classify_invalid_byte(byte_at(pos + 1)), pos + 1);
        const int v2 = lookup(pos + 2);
        if (v2 < 0) return fail(classify_invalid_byte(byte_at(pos + 2)), pos + 2);
        const int v3 = lookup(pos + 3);
        if (v3 < 0) return fail(classify_invalid_byte(byte_at(pos + 3)), pos + 3);
        if constexpr (Write) {
            output[out_pos] = static_cast<char>((v0 << 2) | (v1 >> 4));
            output[out_pos + 1] = static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2));
            output[out_pos + 2] = static_cast<char>(((v2 & 0x03) << 6) | v3);
        }
        pos += 4;
        out_pos += 3;
    }

    const std::size_t rem = data_len - pos;
    if (rem == 0) {
        DecodeResult result{};
        result.written = out_pos;
        result.required = plan.output_size;
        return result;
    }

    if (rem == 2) {
        const int v0 = lookup(pos);
        if (v0 < 0) return fail(classify_invalid_byte(byte_at(pos)), pos);
        const int v1 = lookup(pos + 1);
        if (v1 < 0) return fail(classify_invalid_byte(byte_at(pos + 1)), pos + 1);
        if (options.canonical && (v1 & 0x0F) != 0) {
            return fail(ErrorCode::NonCanonical, data_len - 1);
        }
        if constexpr (Write) {
            output[out_pos] = static_cast<char>((v0 << 2) | (v1 >> 4));
        }
        out_pos += 1;
    } else if (rem == 3) {
        const int v0 = lookup(pos);
        if (v0 < 0) return fail(classify_invalid_byte(byte_at(pos)), pos);
        const int v1 = lookup(pos + 1);
        if (v1 < 0) return fail(classify_invalid_byte(byte_at(pos + 1)), pos + 1);
        const int v2 = lookup(pos + 2);
        if (v2 < 0) return fail(classify_invalid_byte(byte_at(pos + 2)), pos + 2);
        if (options.canonical && (v2 & 0x03) != 0) {
            return fail(ErrorCode::NonCanonical, data_len - 1);
        }
        if constexpr (Write) {
            output[out_pos] = static_cast<char>((v0 << 2) | (v1 >> 4));
            output[out_pos + 1] = static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2));
        }
        out_pos += 2;
    } else {
        // Defensive: make_decode_plan rejects remainder 1.
        return fail(ErrorCode::InvalidLength, data_len);
    }

    DecodeResult result{};
    result.written = out_pos;
    result.required = plan.output_size;
    return result;
}

// Encode the suffix starting at `pos`, which is a multiple of 3. Writes at
// output offset pos / 3 * 4 and returns the total number of characters written.
[[nodiscard]] inline constexpr std::size_t encode_tail(char* output, std::string_view input,
                                                           std::size_t pos, bool padded,
                                                           Alphabet alphabet) noexcept {
    const char* const table = encode_table(alphabet);
    const std::size_t n = input.size();
    std::size_t out_pos = (pos / 3) * 4;

    auto byte_at = [&](std::size_t index) noexcept -> std::uint32_t {
        return static_cast<unsigned char>(input[index]);
    };

    while (pos + 3 <= n) {
        const std::uint32_t triple = (byte_at(pos) << 16) |
                                     (byte_at(pos + 1) << 8) |
                                     byte_at(pos + 2);
        output[out_pos] = table[(triple >> 18) & 0x3F];
        output[out_pos + 1] = table[(triple >> 12) & 0x3F];
        output[out_pos + 2] = table[(triple >> 6) & 0x3F];
        output[out_pos + 3] = table[triple & 0x3F];
        pos += 3;
        out_pos += 4;
    }

    const std::size_t rem = n - pos;
    if (rem == 1) {
        const std::uint32_t b0 = byte_at(pos);
        output[out_pos] = table[(b0 >> 2) & 0x3F];
        output[out_pos + 1] = table[(b0 & 0x03) << 4];
        out_pos += 2;
        if (padded) {
            output[out_pos] = '=';
            output[out_pos + 1] = '=';
            out_pos += 2;
        }
    } else if (rem == 2) {
        const std::uint32_t b0 = byte_at(pos);
        const std::uint32_t b1 = byte_at(pos + 1);
        output[out_pos] = table[(b0 >> 2) & 0x3F];
        output[out_pos + 1] = table[((b0 & 0x03) << 4) | (b1 >> 4)];
        output[out_pos + 2] = table[(b1 & 0x0F) << 2];
        out_pos += 3;
        if (padded) {
            output[out_pos] = '=';
            out_pos += 1;
        }
    }
    return out_pos;
}

DecodeResult decode_avx2(char* output, std::size_t capacity, std::string_view input,
                         const DecodeOptions& options) noexcept;
DecodeResult decode_avx2_with_plan(char* output, std::size_t capacity, std::string_view input,
                                   const DecodeOptions& options, const DecodePlan& plan) noexcept;
DecodeResult validate_avx2(std::string_view input, const DecodeOptions& options) noexcept;
// Inputs shorter than kSmallEncodeLimit use the scalar path below 12 bytes and
// one low-lane 12-byte SIMD block above. On Windows x64, the public wrappers
// dispatch short inputs directly to encode_avx2_small() to avoid the
// callee-saved XMM6-XMM15 prologue of encode_avx2(). encode_avx2() itself
// still handles every length through its internal size dispatcher.
inline constexpr std::size_t kSmallEncodeLimit = 24;
std::size_t encode_avx2(std::span<char> output, std::string_view input,
                        const EncodeOptions& options) noexcept;
#if defined(_WIN32)
std::size_t encode_avx2_small(std::span<char> output, std::string_view input,
                              const EncodeOptions& options) noexcept;
#endif

} // namespace base64_avx2::detail
