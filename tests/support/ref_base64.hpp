// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#pragma once

// Independent reference implementation written directly from the documented v2
// contract. It intentionally shares no code with the library under test: the
// encoder and decoder are straightforward byte-at-a-time loops, and the
// structural planner mirrors the normative table in the public documentation.

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace ref {

inline constexpr std::string_view kStandardAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
inline constexpr std::string_view kUrlSafeAlphabet =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

inline std::string_view alphabet_chars(base64_avx2::Alphabet alphabet) {
    return alphabet == base64_avx2::Alphabet::Standard ? kStandardAlphabet : kUrlSafeAlphabet;
}

inline int decode_value(unsigned char c, base64_avx2::Alphabet alphabet) {
    if (c >= static_cast<unsigned char>('A') && c <= static_cast<unsigned char>('Z')) {
        return c - static_cast<unsigned char>('A');
    }
    if (c >= static_cast<unsigned char>('a') && c <= static_cast<unsigned char>('z')) {
        return c - static_cast<unsigned char>('a') + 26;
    }
    if (c >= static_cast<unsigned char>('0') && c <= static_cast<unsigned char>('9')) {
        return c - static_cast<unsigned char>('0') + 52;
    }
    const char c62 = alphabet == base64_avx2::Alphabet::Standard ? '+' : '-';
    const char c63 = alphabet == base64_avx2::Alphabet::Standard ? '/' : '_';
    if (c == static_cast<unsigned char>(c62)) return 62;
    if (c == static_cast<unsigned char>(c63)) return 63;
    return -1;
}

inline std::size_t encoded_size(std::size_t input_size, bool padded) {
    const std::size_t full = input_size / 3;
    const std::size_t rem = input_size % 3;
    if (rem == 0) return full * 4;
    return full * 4 + (padded ? 4 : rem + 1);
}

inline std::size_t decoded_size_max(std::size_t input_size) {
    const std::size_t full = input_size / 4;
    const std::size_t rem = input_size % 4;
    std::size_t extra = 0;
    if (rem == 2) extra = 1;
    else if (rem == 3) extra = 2;
    return full * 3 + extra;
}

inline std::string encode(std::string_view input, base64_avx2::Alphabet alphabet = base64_avx2::Alphabet::Standard,
                          bool padded = true) {
    const std::string_view table = alphabet_chars(alphabet);
    std::string out;
    out.reserve(encoded_size(input.size(), padded));
    std::size_t pos = 0;
    while (pos + 3 <= input.size()) {
        const unsigned b0 = static_cast<unsigned char>(input[pos]);
        const unsigned b1 = static_cast<unsigned char>(input[pos + 1]);
        const unsigned b2 = static_cast<unsigned char>(input[pos + 2]);
        out.push_back(table[(b0 >> 2) & 0x3F]);
        out.push_back(table[((b0 & 0x03) << 4) | (b1 >> 4)]);
        out.push_back(table[((b1 & 0x0F) << 2) | (b2 >> 6)]);
        out.push_back(table[b2 & 0x3F]);
        pos += 3;
    }
    const std::size_t rem = input.size() - pos;
    if (rem == 1) {
        const unsigned b0 = static_cast<unsigned char>(input[pos]);
        out.push_back(table[(b0 >> 2) & 0x3F]);
        out.push_back(table[(b0 & 0x03) << 4]);
        if (padded) {
            out.push_back('=');
            out.push_back('=');
        }
    } else if (rem == 2) {
        const unsigned b0 = static_cast<unsigned char>(input[pos]);
        const unsigned b1 = static_cast<unsigned char>(input[pos + 1]);
        out.push_back(table[(b0 >> 2) & 0x3F]);
        out.push_back(table[((b0 & 0x03) << 4) | (b1 >> 4)]);
        out.push_back(table[(b1 & 0x0F) << 2]);
        if (padded) out.push_back('=');
    }
    return out;
}

struct DecodeOutcome {
    bool ok = true;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::string output;
};

// Reference decoder: structural step, then left-to-right payload validation,
// then canonical trailing-bit check, then decoding. Error precedence follows
// the documented contract exactly.
inline DecodeOutcome decode(std::string_view input,
                            base64_avx2::Alphabet alphabet = base64_avx2::Alphabet::Standard,
                            base64_avx2::DecodePadding padding = base64_avx2::DecodePadding::Required,
                            bool canonical = true) {
    DecodeOutcome outcome;
    const std::size_t n = input.size();
    if (n == 0) return outcome;

    auto fail = [&outcome](base64_avx2::ErrorCode code, std::size_t index) {
        outcome.ok = false;
        outcome.code = code;
        outcome.index = index;
        outcome.output.clear();
        return outcome;
    };

    std::size_t trailing = 0;
    while (trailing < n && input[n - 1 - trailing] == '=') ++trailing;

    std::size_t data_len = 0;
    switch (padding) {
    case base64_avx2::DecodePadding::Required:
        if (n % 4 != 0) return fail(base64_avx2::ErrorCode::InvalidLength, n);
        if (trailing > 2) return fail(base64_avx2::ErrorCode::InvalidPadding, n - trailing);
        data_len = n - trailing;
        break;
    case base64_avx2::DecodePadding::Omitted:
        // The whole input is payload; any '=' is reported by the character scan.
        if (n % 4 == 1) return fail(base64_avx2::ErrorCode::InvalidLength, n);
        data_len = n;
        break;
    case base64_avx2::DecodePadding::Optional:
        if (input[n - 1] == '=') {
            if (n % 4 != 0) return fail(base64_avx2::ErrorCode::InvalidLength, n);
            if (trailing > 2) return fail(base64_avx2::ErrorCode::InvalidPadding, n - trailing);
            data_len = n - trailing;
        } else {
            if (n % 4 == 1) return fail(base64_avx2::ErrorCode::InvalidLength, n);
            data_len = n;
        }
        break;
    }

    for (std::size_t i = 0; i < data_len; ++i) {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        if (c == static_cast<unsigned char>('=')) {
            return fail(base64_avx2::ErrorCode::InvalidPadding, i);
        }
        if (decode_value(c, alphabet) < 0) {
            return fail(base64_avx2::ErrorCode::InvalidCharacter, i);
        }
    }

    const std::size_t rem = data_len % 4;
    if (canonical && rem != 0) {
        const int last = decode_value(static_cast<unsigned char>(input[data_len - 1]), alphabet);
        const int unused_mask = (rem == 2) ? 0x0F : 0x03;
        if ((last & unused_mask) != 0) {
            return fail(base64_avx2::ErrorCode::NonCanonical, data_len - 1);
        }
    }

    outcome.output.reserve(decoded_size_max(data_len));
    std::size_t pos = 0;
    while (pos + 4 <= data_len) {
        const int v0 = decode_value(static_cast<unsigned char>(input[pos]), alphabet);
        const int v1 = decode_value(static_cast<unsigned char>(input[pos + 1]), alphabet);
        const int v2 = decode_value(static_cast<unsigned char>(input[pos + 2]), alphabet);
        const int v3 = decode_value(static_cast<unsigned char>(input[pos + 3]), alphabet);
        outcome.output.push_back(static_cast<char>((v0 << 2) | (v1 >> 4)));
        outcome.output.push_back(static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2)));
        outcome.output.push_back(static_cast<char>(((v2 & 0x03) << 6) | v3));
        pos += 4;
    }
    if (rem == 2) {
        const int v0 = decode_value(static_cast<unsigned char>(input[pos]), alphabet);
        const int v1 = decode_value(static_cast<unsigned char>(input[pos + 1]), alphabet);
        outcome.output.push_back(static_cast<char>((v0 << 2) | (v1 >> 4)));
    } else if (rem == 3) {
        const int v0 = decode_value(static_cast<unsigned char>(input[pos]), alphabet);
        const int v1 = decode_value(static_cast<unsigned char>(input[pos + 1]), alphabet);
        const int v2 = decode_value(static_cast<unsigned char>(input[pos + 2]), alphabet);
        outcome.output.push_back(static_cast<char>((v0 << 2) | (v1 >> 4)));
        outcome.output.push_back(static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2)));
    } else if (rem == 1) {
        // Unreachable by construction; kept as a defensive failure.
        return fail(base64_avx2::ErrorCode::InvalidLength, n);
    }
    return outcome;
}

inline bool is_valid(std::string_view input,
                     base64_avx2::Alphabet alphabet = base64_avx2::Alphabet::Standard,
                     base64_avx2::DecodePadding padding = base64_avx2::DecodePadding::Required,
                     bool canonical = true) {
    return decode(input, alphabet, padding, canonical).ok;
}

} // namespace ref
