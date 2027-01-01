// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "kernel.hpp"

#include <immintrin.h>

#include <cstdlib>
#include <cstdint>
#include <cstring>

namespace base64_avx2::detail {
namespace {

// Algorithmic lineage: this AVX2 codec follows the 24->32 encode and 32->24
// decode strategies described by Muła and Lemire (2018), with refinements
// inspired by aklomp/base64 and simdutf:
//   - encoder: overlap-load reshuffle using shifts/multiplies, four-block
//     unrolling, and a 12-byte SIMD tail;
//   - decoder: fused hash-LUT validation/translation (aqrit's table scheme as
//     used by simdutf), a 128-character unrolled loop, vpermd-free exact-tail
//     stores, and a 16-character SIMD tail. No runtime dispatch is performed.

// ---------------------------------------------------------------------------
// Compile-time alphabet tables
// ---------------------------------------------------------------------------

alignas(32) constexpr std::uint8_t kHashDeltaAsso[32] = {
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x0F,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x0F,
};
alignas(32) constexpr std::uint8_t kStdCheckAsso[32] = {
    0x0D, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x03, 0x07, 0x0B, 0x0B, 0x0B, 0x0F,
    0x0D, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x03, 0x07, 0x0B, 0x0B, 0x0B, 0x0F,
};
alignas(32) constexpr std::uint8_t kUrlCheckAsso[32] = {
    0x0D, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x03, 0x07, 0x0B, 0x0E, 0x0B, 0x06,
    0x0D, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x03, 0x07, 0x0B, 0x0E, 0x0B, 0x06,
};
alignas(32) constexpr std::uint8_t kStdDeltaValues[32] = {
    0x00, 0x00, 0x00, 0x13, 0x04, 0xBF, 0xBF, 0xB9, 0xB9, 0x00, 0x10, 0xC3, 0xBF, 0xBF, 0xB9, 0xB9,
    0x00, 0x00, 0x00, 0x13, 0x04, 0xBF, 0xBF, 0xB9, 0xB9, 0x00, 0x10, 0xC3, 0xBF, 0xBF, 0xB9, 0xB9,
};
alignas(32) constexpr std::uint8_t kUrlDeltaValues[32] = {
    0x00, 0x00, 0x00, 0x13, 0x04, 0xBF, 0xBF, 0xB9, 0xB9, 0x00, 0x11, 0xC3, 0xBF, 0xE0, 0xB9, 0xB9,
    0x00, 0x00, 0x00, 0x13, 0x04, 0xBF, 0xBF, 0xB9, 0xB9, 0x00, 0x11, 0xC3, 0xBF, 0xE0, 0xB9, 0xB9,
};
alignas(32) constexpr std::uint8_t kStdCheckValues[32] = {
    0x80, 0x80, 0x80, 0x80, 0xCF, 0xBF, 0xD5, 0xA6, 0xB5, 0x86, 0xD1, 0x80, 0xB1, 0x80, 0x91, 0x80,
    0x80, 0x80, 0x80, 0x80, 0xCF, 0xBF, 0xD5, 0xA6, 0xB5, 0x86, 0xD1, 0x80, 0xB1, 0x80, 0x91, 0x80,
};
alignas(32) constexpr std::uint8_t kUrlCheckValues[32] = {
    0x80, 0x80, 0x80, 0x80, 0xCF, 0xBF, 0xB6, 0xA6, 0xB5, 0xA1, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80,
    0x80, 0x80, 0x80, 0x80, 0xCF, 0xBF, 0xB6, 0xA6, 0xB5, 0xA1, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80,
};

// Translate LUT for the encoder, indexed after the range reduction in
// encode_translate(): [0] -> A-Z (+65), [1] -> a-z (+71), [2..11] -> 0-9 (-4),
// [12] -> character 62, [13] -> character 63.
alignas(32) constexpr std::int8_t kStdTranslate[32] = {
    65, 71, -4, -4, -4, -4, -4, -4, -4, -4, -4, -4, -19, -16, 0, 0,
    65, 71, -4, -4, -4, -4, -4, -4, -4, -4, -4, -4, -19, -16, 0, 0,
};
alignas(32) constexpr std::int8_t kUrlTranslate[32] = {
    65, 71, -4, -4, -4, -4, -4, -4, -4, -4, -4, -4, -17, 32, 0, 0,
    65, 71, -4, -4, -4, -4, -4, -4, -4, -4, -4, -4, -17, 32, 0, 0,
};

template <typename T>
[[nodiscard]] inline __m256i load_table(const T* table) noexcept {
    return _mm256_load_si256(reinterpret_cast<const __m256i*>(table));
}

// ---------------------------------------------------------------------------
// AVX2 encoder
// ---------------------------------------------------------------------------

[[nodiscard]] inline __m256i encode_reshuffle_prepared(__m256i in) noexcept {
    const __m256i t0 = _mm256_and_si256(in, _mm256_set1_epi32(0x0FC0FC00));
    const __m256i t1 = _mm256_mulhi_epu16(t0, _mm256_set1_epi32(0x04000040));
    const __m256i t2 = _mm256_and_si256(in, _mm256_set1_epi32(0x003F03F0));
    const __m256i t3 = _mm256_mullo_epi16(t2, _mm256_set1_epi32(0x01000010));
    return _mm256_or_si256(t1, t3);
}

[[nodiscard]] inline __m256i encode_reshuffle(__m256i input) noexcept {
    // The input is expected to have four ignored bytes before the 24 bytes to
    // encode (see the first-block permutation and the overlap load below).
    const __m256i in = _mm256_shuffle_epi8(input, _mm256_set_epi8(
        10, 11, 9, 10, 7, 8, 6, 7, 4, 5, 3, 4, 1, 2, 0, 1,
        14, 15, 13, 14, 11, 12, 10, 11, 8, 9, 7, 8, 5, 6, 4, 5));
    return encode_reshuffle_prepared(in);
}

[[nodiscard]] inline __m256i encode_translate(__m256i in, __m256i lut) noexcept {
    // Values 0..25 -> index 0, 26..51 -> index 1, 52..61 -> 2..11,
    // 62 -> 12, 63 -> 13. Then add the absolute alphabet offset.
    __m256i indices = _mm256_subs_epu8(in, _mm256_set1_epi8(51));
    const __m256i mask = _mm256_cmpgt_epi8(in, _mm256_set1_epi8(25));
    indices = _mm256_sub_epi8(indices, mask);
    return _mm256_add_epi8(in, _mm256_shuffle_epi8(lut, indices));
}

// Encode exactly 12 input bytes into 16 output bytes without reading past
// src + 12. Uses the 128-bit shuffle pattern accepted by the same mul/shift
// reshuffle math in the low 128-bit lane.
[[nodiscard]] inline __m256i encode_twelve_block(const unsigned char* src,
                                                 __m256i lut) noexcept {
    __m128i raw = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(src));
    std::uint32_t last4 = 0;
    std::memcpy(&last4, src + 8, sizeof(last4));
    raw = _mm_insert_epi32(raw, static_cast<int>(last4), 2);
    const __m128i shuffled = _mm_shuffle_epi8(
        raw, _mm_set_epi8(10, 11, 9, 10, 7, 8, 6, 7, 4, 5, 3, 4, 1, 2, 0, 1));
    const __m256i prepared = _mm256_castsi128_si256(shuffled);
    return encode_translate(encode_reshuffle_prepared(prepared), lut);
}

[[nodiscard]] inline __m256i encode_first_block(const unsigned char* src,
                                                __m256i lut) noexcept {
    __m256i input = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src));
    // Duplicate dword 0 so the 4-byte prefix expected by encode_reshuffle
    // exists while bytes 4..27 hold source bytes 0..23.
    input = _mm256_permutevar8x32_epi32(input, _mm256_setr_epi32(0, 0, 1, 2, 3, 4, 5, 6));
    return encode_translate(encode_reshuffle(input), lut);
}

[[nodiscard]] inline __m256i encode_shifted_block(const unsigned char* load_at,
                                                  __m256i lut) noexcept {
    const __m256i input = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(load_at));
    return encode_translate(encode_reshuffle(input), lut);
}

// Large-input encoder. Precondition: input.size() >= kSmallEncodeLimit;
// encode_selected() enforces it before calling this function.
template <Alphabet A>
std::size_t encode_large_impl(std::span<char> output, std::string_view input,
                              const EncodeOptions& options) noexcept {
    const std::size_t n = input.size();
    const auto* const src = reinterpret_cast<const unsigned char*>(input.data());
    char* const dst = output.data();
    const __m256i lut = load_table(A == Alphabet::Standard ? kStdTranslate : kUrlTranslate);
    std::size_t pos = 0;
    std::size_t out_pos = 0;

    if (n >= 32) {
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst), encode_first_block(src, lut));
    } else {
        // 24..31 bytes: copy the first 24 bytes so the 32-byte load is in bounds.
        alignas(32) unsigned char tmp[32] = {};
        std::memcpy(tmp, src, 24);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst), encode_first_block(tmp, lut));
    }
    pos = 24;
    out_pos = 32;

    // Each shifted block loads 32 bytes at (block_start - 4) and consumes 24.
    // The last of four loads ends at pos + 99, hence the pos + 100 condition.
    while (pos + 100 <= n) {
        const __m256i in_a = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + pos - 4));
        const __m256i in_b = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + pos + 20));
        const __m256i in_c = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + pos + 44));
        const __m256i in_d = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + pos + 68));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos),
                            encode_translate(encode_reshuffle(in_a), lut));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos + 32),
                            encode_translate(encode_reshuffle(in_b), lut));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos + 64),
                            encode_translate(encode_reshuffle(in_c), lut));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos + 96),
                            encode_translate(encode_reshuffle(in_d), lut));
        pos += 96;
        out_pos += 128;
    }
    while (pos + 28 <= n) {
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos),
                            encode_shifted_block(src + pos - 4, lut));
        pos += 24;
        out_pos += 32;
    }
    if (n - pos >= 24) {
        // The final full block has no 4-byte prefix available in the input.
        alignas(32) unsigned char tmp[32] = {};
        std::memcpy(tmp, src + pos, 24);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + out_pos),
                            encode_first_block(tmp, lut));
        pos += 24;
        out_pos += 32;
    }
    if (n - pos >= 12) {
        // Vectorize one 12-byte tail quantum, leaving fewer than 12 bytes for
        // the scalar tail. This also speeds up 64-byte inputs (48 + 12 + 4).
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + out_pos),
                         _mm256_castsi256_si128(encode_twelve_block(src + pos, lut)));
        pos += 12;
    }
    return encode_tail(dst, input, pos, options.padded, A);
}

// Short-input encoder: scalar below 12 bytes, otherwise one 12-byte low-lane
// SIMD block followed by the scalar tail. The Windows public wrappers call this
// path directly to avoid the callee-saved XMM6-XMM15 prologue of encode_avx2.
template <Alphabet A>
std::size_t encode_small_impl(char* dst, std::string_view input,
                              const EncodeOptions& options) noexcept {
    if (input.size() < 12) return encode_tail(dst, input, 0, options.padded, A);
    const auto* const src = reinterpret_cast<const unsigned char*>(input.data());
    const __m256i lut = load_table(A == Alphabet::Standard ? kStdTranslate : kUrlTranslate);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst),
                     _mm256_castsi256_si128(encode_twelve_block(src, lut)));
    return encode_tail(dst, input, 12, options.padded, A);
}

// Single size dispatcher for every platform. On Windows x64 the public wrappers
// bypass encode_avx2 for short inputs; direct internal callers still stay safe
// because the length check lives here as well.
template <Alphabet A>
std::size_t encode_selected(std::span<char> output, std::string_view input,
                            const EncodeOptions& options) noexcept {
    if (input.size() < kSmallEncodeLimit) {
        return encode_small_impl<A>(output.data(), input, options);
    }
    return encode_large_impl<A>(output, input, options);
}

// ---------------------------------------------------------------------------
// AVX2 decoder
// ---------------------------------------------------------------------------

[[nodiscard]] inline __m256i decode_pack(__m256i values) noexcept {
    const __m256i merged = _mm256_maddubs_epi16(values, _mm256_set1_epi32(0x01400140));
    const __m256i packed = _mm256_madd_epi16(merged, _mm256_set1_epi32(0x00011000));
    // Each lane now holds 12 contiguous output bytes in its low 12 bytes.
    return _mm256_shuffle_epi8(packed, _mm256_setr_epi8(
        2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1,
        2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1));
}

[[nodiscard]] inline __m256i hash_decode_register(__m256i in, __m256i delta_asso,
                                                 __m256i check_asso, __m256i delta_values,
                                                 __m256i check_values, int& error) noexcept {
    const __m256i shifted = _mm256_srli_epi32(in, 3);
    const __m256i delta_hash = _mm256_avg_epu8(_mm256_shuffle_epi8(delta_asso, in), shifted);
    const __m256i check_hash = _mm256_avg_epu8(_mm256_shuffle_epi8(check_asso, in), shifted);
    const __m256i values = _mm256_adds_epi8(_mm256_shuffle_epi8(delta_values, delta_hash), in);
    const __m256i check = _mm256_adds_epi8(_mm256_shuffle_epi8(check_values, check_hash), in);
    // A set sign bit in any check byte marks an invalid character.
    error = _mm256_movemask_epi8(check);
    return values;
}

[[nodiscard]] inline __m256i hash_decode_values(const unsigned char* src,
                                                __m256i delta_asso, __m256i check_asso,
                                                __m256i delta_values, __m256i check_values,
                                                int& error) noexcept {
    const __m256i in = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src));
    return hash_decode_register(in, delta_asso, check_asso, delta_values, check_values, error);
}

// Decode exactly 16 characters into 12 output bytes in the low lane. The high
// lane is zero and its error bits are masked out.
[[nodiscard]] inline __m256i hash_decode_values_16(const unsigned char* src,
                                                  __m256i delta_asso, __m256i check_asso,
                                                  __m256i delta_values, __m256i check_values,
                                                  int& error) noexcept {
    const __m256i in = _mm256_zextsi128_si256(
        _mm_loadu_si128(reinterpret_cast<const __m128i*>(src)));
    int raw_error = 0;
    const __m256i values =
        hash_decode_register(in, delta_asso, check_asso, delta_values, check_values, raw_error);
    error = raw_error & 0xFFFF;
    return values;
}

// Writes 28 bytes for a 24-byte block. The four trailing bytes overlap the
// next block or the scalar tail and are always overwritten before returning.
// Callers must ensure out_pos + 28 <= plan.output_size.
inline void store_overlap(char* dst, __m256i packed) noexcept {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst), _mm256_castsi256_si128(packed));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 12), _mm256_extracti128_si256(packed, 1));
}

// Writes exactly 24 bytes: no vpermd and no stores beyond the returned length.
inline void store_exact(char* dst, __m256i packed) noexcept {
    const __m128i high = _mm256_extracti128_si256(packed, 1);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst), _mm256_castsi256_si128(packed));
    _mm_storel_epi64(reinterpret_cast<__m128i*>(dst + 12), high);
    const std::int32_t last = _mm_extract_epi32(high, 2);
    std::memcpy(dst + 20, &last, sizeof(last));
}

// Writes exactly six bytes: the decoded result of two full Base64 quads.
inline void store_six_exact(char* dst, __m256i packed) noexcept {
    const __m128i low = _mm256_castsi256_si128(packed);
    const std::uint32_t first = static_cast<std::uint32_t>(_mm_cvtsi128_si32(low));
    std::memcpy(dst, &first, sizeof(first));
    const std::uint16_t last = static_cast<std::uint16_t>(_mm_extract_epi16(low, 2));
    std::memcpy(dst + 4, &last, sizeof(last));
}

// 12-byte tail helpers for a 16-character block. Callers use the 16-byte store
// only when four or more decoded bytes follow and will overwrite the padding.
inline void store_twelve_overlap(char* dst, __m256i packed) noexcept {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst), _mm256_castsi256_si128(packed));
}

inline void store_twelve_exact(char* dst, __m256i packed) noexcept {
    const __m128i low = _mm256_castsi256_si128(packed);
    _mm_storel_epi64(reinterpret_cast<__m128i*>(dst), low);
    const std::int32_t last = _mm_extract_epi32(low, 2);
    std::memcpy(dst + 8, &last, sizeof(last));
}

template <Alphabet A, bool Write>
[[nodiscard]] DecodeResult decode_avx2_impl([[maybe_unused]] char* output,
                                            [[maybe_unused]] std::size_t capacity,
                                            std::string_view input,
                                            const DecodeOptions& options,
                                            const DecodePlan& plan) noexcept {
    if (!plan.ok()) {
        DecodeResult result{};
        result.error = plan.error;
        result.error_index = plan.error_index;
        return result;
    }

    if constexpr (Write) {
        if (plan.output_size > capacity) {
            const DecodeResult validation =
                decode_avx2_impl<A, false>(nullptr, 0, input, options, plan);
            if (!validation.ok()) return validation;
            DecodeResult result{};
            result.required = plan.output_size;
            result.error = ErrorCode::OutputTooSmall;
            result.error_index = npos;
            return result;
        }
    }

    const auto* const src = reinterpret_cast<const unsigned char*>(input.data());
    const std::size_t data_len = plan.data_len;
    std::size_t pos = 0;

    if (data_len >= 8) {
        const __m256i delta_asso = load_table(kHashDeltaAsso);
        const __m256i check_asso = load_table(A == Alphabet::Standard ? kStdCheckAsso : kUrlCheckAsso);
        const __m256i delta_values = load_table(A == Alphabet::Standard ? kStdDeltaValues : kUrlDeltaValues);
        const __m256i check_values = load_table(A == Alphabet::Standard ? kStdCheckValues : kUrlCheckValues);

        if (data_len >= 32) {
            // 128 characters (four independent blocks) per iteration. Validation
            // and 6-bit mapping are fused via a hash lookup; only mapped vectors
            // stay live across the single combined error branch.
            while (pos + 128 <= data_len) {
                int e0 = 0;
                int e1 = 0;
                int e2 = 0;
                int e3 = 0;
                const __m256i v0 = hash_decode_values(src + pos, delta_asso, check_asso,
                                                      delta_values, check_values, e0);
                const __m256i v1 = hash_decode_values(src + pos + 32, delta_asso, check_asso,
                                                      delta_values, check_values, e1);
                const __m256i v2 = hash_decode_values(src + pos + 64, delta_asso, check_asso,
                                                      delta_values, check_values, e2);
                const __m256i v3 = hash_decode_values(src + pos + 96, delta_asso, check_asso,
                                                      delta_values, check_values, e3);
                if ((e0 | e1 | e2 | e3) != 0) break;
                if constexpr (Write) {
                    const std::size_t out_pos = (pos / 4) * 3;
                    const __m256i p0 = decode_pack(v0);
                    const __m256i p1 = decode_pack(v1);
                    store_overlap(output + out_pos, p0);
                    store_overlap(output + out_pos + 24, p1);
                    const __m256i p2 = decode_pack(v2);
                    const __m256i p3 = decode_pack(v3);
                    store_overlap(output + out_pos + 48, p2);
                    if (out_pos + 100 <= plan.output_size) {
                        store_overlap(output + out_pos + 72, p3);
                    } else {
                        store_exact(output + out_pos + 72, p3);
                    }
                }
                pos += 128;
            }

            while (pos + 64 <= data_len) {
                int e0 = 0;
                int e1 = 0;
                const __m256i v0 = hash_decode_values(src + pos, delta_asso, check_asso,
                                                      delta_values, check_values, e0);
                const __m256i v1 = hash_decode_values(src + pos + 32, delta_asso, check_asso,
                                                      delta_values, check_values, e1);
                if ((e0 | e1) != 0) break;
                if constexpr (Write) {
                    const __m256i p0 = decode_pack(v0);
                    const __m256i p1 = decode_pack(v1);
                    const std::size_t out_pos = (pos / 4) * 3;
                    store_overlap(output + out_pos, p0);
                    if (out_pos + 52 <= plan.output_size) {
                        store_overlap(output + out_pos + 24, p1);
                    } else {
                        store_exact(output + out_pos + 24, p1);
                    }
                }
                pos += 64;
            }

            while (pos + 32 <= data_len) {
                int e = 0;
                const __m256i v = hash_decode_values(src + pos, delta_asso, check_asso,
                                                     delta_values, check_values, e);
                if (e != 0) break;
                if constexpr (Write) {
                    const __m256i p = decode_pack(v);
                    const std::size_t out_pos = (pos / 4) * 3;
                    if (out_pos + 28 <= plan.output_size) {
                        store_overlap(output + out_pos, p);
                    } else {
                        store_exact(output + out_pos, p);
                    }
                }
                pos += 32;
            }
        }

        if (data_len - pos >= 16) {
            int error = 0;
            const __m256i values = hash_decode_values_16(
                src + pos, delta_asso, check_asso, delta_values, check_values, error);
            if (error == 0) {
                if constexpr (Write) {
                    const __m256i packed = decode_pack(values);
                    const std::size_t out_pos = (pos / 4) * 3;
                    if (out_pos + 16 <= plan.output_size) {
                        store_twelve_overlap(output + out_pos, packed);
                    } else {
                        store_twelve_exact(output + out_pos, packed);
                    }
                }
                pos += 16;
            }
        }

        if (data_len - pos >= 8) {
            // Decode two full quads with the same hash lookup. The load is
            // exactly eight bytes; error bits from lanes 8..15 are ignored.
            const __m256i in = _mm256_zextsi128_si256(
                _mm_loadl_epi64(reinterpret_cast<const __m128i*>(src + pos)));
            int raw_error = 0;
            const __m256i values = hash_decode_register(
                in, delta_asso, check_asso, delta_values, check_values, raw_error);
            if ((raw_error & 0xFF) == 0) {
                if constexpr (Write) {
                    store_six_exact(output + (pos / 4) * 3, decode_pack(values));
                }
                pos += 8;
            }
        }
    }

    return decode_tail<Write>(output, pos, input, plan, options);
}
} // namespace

std::size_t encode_avx2(std::span<char> output, std::string_view input,
                        const EncodeOptions& options) noexcept {
    if (options.alphabet == Alphabet::Standard) {
        return encode_selected<Alphabet::Standard>(output, input, options);
    }
    if (options.alphabet == Alphabet::UrlSafe) {
        return encode_selected<Alphabet::UrlSafe>(output, input, options);
    }
    // The public API rejects unknown alphabets; never silently treat one as
    // UrlSafe if an internal caller passes an invalid enumerator.
    std::abort();
}

#if defined(_WIN32)
std::size_t encode_avx2_small(std::span<char> output, std::string_view input,
                              const EncodeOptions& options) noexcept {
    if (options.alphabet == Alphabet::Standard) {
        return encode_small_impl<Alphabet::Standard>(output.data(), input, options);
    }
    if (options.alphabet == Alphabet::UrlSafe) {
        return encode_small_impl<Alphabet::UrlSafe>(output.data(), input, options);
    }
    std::abort();
}
#endif

template <bool Write>
[[nodiscard]] DecodeResult decode_avx2_dispatch(char* output, std::size_t capacity,
                                                std::string_view input,
                                                const DecodeOptions& options,
                                                const DecodePlan& plan) noexcept {
    if (options.alphabet == Alphabet::Standard) {
        return decode_avx2_impl<Alphabet::Standard, Write>(output, capacity, input, options, plan);
    }
    if (options.alphabet == Alphabet::UrlSafe) {
        return decode_avx2_impl<Alphabet::UrlSafe, Write>(output, capacity, input, options, plan);
    }
    DecodeResult result{};
    result.error = ErrorCode::InvalidAlphabet;
    result.error_index = npos;
    return result;
}

DecodeResult decode_avx2(char* output, std::size_t capacity, std::string_view input,
                         const DecodeOptions& options) noexcept {
    const DecodePlan plan = make_decode_plan(input, options.padding);
    return decode_avx2_dispatch<true>(output, capacity, input, options, plan);
}

DecodeResult decode_avx2_with_plan(char* output, std::size_t capacity, std::string_view input,
                                   const DecodeOptions& options, const DecodePlan& plan) noexcept {
    return decode_avx2_dispatch<true>(output, capacity, input, options, plan);
}

DecodeResult validate_avx2(std::string_view input, const DecodeOptions& options) noexcept {
    const DecodePlan plan = make_decode_plan(input, options.padding);
    return decode_avx2_dispatch<false>(nullptr, 0, input, options, plan);
}

} // namespace base64_avx2::detail
