// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// base64-avx2 2.x: the compiled library requires AVX2 instructions and an
// AVX2-capable CPU. No runtime CPU detection or scalar fallback is performed.
#pragma once

#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#define BASE64_AVX2_VERSION_MAJOR 2
#define BASE64_AVX2_VERSION_MINOR 0
#define BASE64_AVX2_VERSION_PATCH 0

#if defined(_WIN32) && defined(BASE64_AVX2_SHARED) && BASE64_AVX2_SHARED
#  if defined(BASE64_AVX2_BUILDING)
#    define BASE64_AVX2_API __declspec(dllexport)
#  else
#    define BASE64_AVX2_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && defined(BASE64_AVX2_SHARED) && BASE64_AVX2_SHARED
#  define BASE64_AVX2_API __attribute__((visibility("default")))
#else
#  define BASE64_AVX2_API
#endif

namespace base64_avx2 {

inline constexpr int version_major = BASE64_AVX2_VERSION_MAJOR;
inline constexpr int version_minor = BASE64_AVX2_VERSION_MINOR;
inline constexpr int version_patch = BASE64_AVX2_VERSION_PATCH;
inline constexpr std::string_view version = "2.0.0";

/// Sentinel returned by Error::index() when the error has no input position.
inline constexpr std::size_t npos = static_cast<std::size_t>(-1);

/// RFC 4648 alphabets. The alphabet is never auto-detected.
enum class Alphabet {
    Standard, ///< A-Z a-z 0-9 + /
    UrlSafe,  ///< A-Z a-z 0-9 - _
};

/// How decoding treats '=' padding.
enum class DecodePadding {
    Required, ///< Padded form only: input length must be a multiple of 4 and use '=' where needed.
    Optional, ///< Accept both padded and unpadded forms.
    Omitted,  ///< Unpadded form only: any '=' is rejected.
};

struct EncodeOptions {
    Alphabet alphabet = Alphabet::Standard;
    bool padded = true; ///< Append RFC 4648 padding when the final quantum is incomplete.
};

struct DecodeOptions {
    Alphabet alphabet = Alphabet::Standard;
    DecodePadding padding = DecodePadding::Required;
    bool canonical = true; ///< Reject non-zero unused bits in the final partial quantum.
};

enum class ErrorCode {
    Ok,
    InvalidLength,
    InvalidCharacter,
    InvalidPadding,
    NonCanonical,
    OutputTooSmall,
};

/// Base class for all failures reported by this library.
///
/// index() is the zero-based input byte offset for input errors, and npos for
/// OutputTooSmall. Structural length/padding errors are reported before
/// character errors; otherwise the first offending byte is reported.
class BASE64_AVX2_API Error : public std::invalid_argument {
public:
    Error(ErrorCode code, std::size_t index, std::string message);
    ~Error() noexcept override;

    ErrorCode code() const noexcept { return code_; }
    std::size_t index() const noexcept { return index_; }

private:
    ErrorCode code_;
    std::size_t index_;
};

/// Number of output characters for an input of input_size bytes.
[[nodiscard]] inline constexpr std::size_t encoded_size(std::size_t input_size,
                                                         bool padded = true) noexcept {
    const std::size_t full = input_size / 3;
    const std::size_t rem = input_size % 3;
    return full * 4 + (rem == 0 ? 0 : padded ? 4 : rem + 1);
}

/// Upper bound on decoded bytes for an input of input_size characters.
[[nodiscard]] inline constexpr std::size_t decoded_size_max(std::size_t input_size) noexcept {
    const std::size_t full = input_size / 4;
    const std::size_t rem = input_size % 4;
    return full * 3 + (rem == 2 ? 1 : rem == 3 ? 2 : 0);
}

namespace detail {

BASE64_AVX2_API std::string encode_runtime(std::string_view input, EncodeOptions options);
BASE64_AVX2_API std::string decode_runtime(std::string_view input, DecodeOptions options);
BASE64_AVX2_API std::size_t encode_into_runtime(std::span<char> output, std::string_view input,
                                                EncodeOptions options);
BASE64_AVX2_API std::size_t decode_into_runtime(std::span<char> output, std::string_view input,
                                                DecodeOptions options);
BASE64_AVX2_API bool validate_runtime(std::string_view input, DecodeOptions options) noexcept;

// Scalar evaluation used only while a call is being constant-evaluated. Runtime
// calls always take the AVX2 implementation in the compiled library.
struct ConstexprDecodePlan {
    std::size_t data_len = 0;
    std::size_t output_size = 0;
    std::size_t error_index = 0;
    ErrorCode error = ErrorCode::Ok;
};

[[nodiscard]] constexpr ConstexprDecodePlan constexpr_make_decode_plan(std::string_view input,
                                                                      DecodePadding padding) noexcept {
    ConstexprDecodePlan plan{};
    const std::size_t n = input.size();
    if (n == 0) return plan;

    std::size_t trailing = 0;
    for (std::size_t i = n; i > 0 && input[i - 1] == '='; --i) {
        ++trailing;
    }

    auto fail = [&](ErrorCode code, std::size_t index) noexcept {
        ConstexprDecodePlan bad{};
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
        return fail(ErrorCode::InvalidLength, n);
    }

    const std::size_t full = plan.data_len / 4;
    const std::size_t rem = plan.data_len % 4;
    if (rem == 1) return fail(ErrorCode::InvalidLength, n);
    plan.output_size = full * 3 + (rem == 2 ? 1 : rem == 3 ? 2 : 0);
    return plan;
}

[[nodiscard]] constexpr char constexpr_encode_char(unsigned value, Alphabet alphabet) noexcept {
    if (value < 26) return static_cast<char>('A' + value);
    if (value < 52) return static_cast<char>('a' + (value - 26));
    if (value < 62) return static_cast<char>('0' + (value - 52));
    if (value == 62) return alphabet == Alphabet::Standard ? '+' : '-';
    return alphabet == Alphabet::Standard ? '/' : '_';
}

[[nodiscard]] constexpr int constexpr_decode_char(unsigned char byte, Alphabet alphabet) noexcept {
    if (byte >= static_cast<unsigned char>('A') && byte <= static_cast<unsigned char>('Z')) {
        return static_cast<int>(byte - static_cast<unsigned char>('A'));
    }
    if (byte >= static_cast<unsigned char>('a') && byte <= static_cast<unsigned char>('z')) {
        return 26 + static_cast<int>(byte - static_cast<unsigned char>('a'));
    }
    if (byte >= static_cast<unsigned char>('0') && byte <= static_cast<unsigned char>('9')) {
        return 52 + static_cast<int>(byte - static_cast<unsigned char>('0'));
    }
    if (alphabet == Alphabet::Standard) {
        if (byte == static_cast<unsigned char>('+')) return 62;
        if (byte == static_cast<unsigned char>('/')) return 63;
    } else {
        if (byte == static_cast<unsigned char>('-')) return 62;
        if (byte == static_cast<unsigned char>('_')) return 63;
    }
    return -1;
}

struct ConstexprCheck {
    ErrorCode error = ErrorCode::Ok;
    std::size_t index = 0;
};

[[nodiscard]] constexpr ConstexprCheck constexpr_check_payload(
    std::string_view input, const ConstexprDecodePlan& plan, const DecodeOptions& options) noexcept {
    const std::size_t data_len = plan.data_len;
    for (std::size_t i = 0; i < data_len; ++i) {
        const unsigned char byte = static_cast<unsigned char>(input[i]);
        if (constexpr_decode_char(byte, options.alphabet) < 0) {
            return {byte == static_cast<unsigned char>('=') ? ErrorCode::InvalidPadding
                                                             : ErrorCode::InvalidCharacter,
                    i};
        }
    }
    const std::size_t rem = data_len % 4;
    if (options.canonical && rem != 0) {
        const int last =
            constexpr_decode_char(static_cast<unsigned char>(input[data_len - 1]), options.alphabet);
        if (rem == 2 && (last & 0x0F) != 0) return {ErrorCode::NonCanonical, data_len - 1};
        if (rem == 3 && (last & 0x03) != 0) return {ErrorCode::NonCanonical, data_len - 1};
    }
    return {};
}

[[nodiscard]] constexpr bool constexpr_validate(std::string_view input,
                                                const DecodeOptions& options) noexcept {
    const ConstexprDecodePlan plan = constexpr_make_decode_plan(input, options.padding);
    if (plan.error != ErrorCode::Ok) return false;
    return constexpr_check_payload(input, plan, options).error == ErrorCode::Ok;
}

[[nodiscard]] constexpr std::size_t constexpr_encode_into(std::span<char> output,
                                                          std::string_view input,
                                                          const EncodeOptions& options) {
    const std::size_t required = encoded_size(input.size(), options.padded);
    if (output.size() < required) {
        throw Error(ErrorCode::OutputTooSmall, npos, "base64: output buffer too small");
    }

    std::size_t in = 0;
    std::size_t out = 0;
    while (in + 3 <= input.size()) {
        const unsigned b0 = static_cast<unsigned char>(input[in]);
        const unsigned b1 = static_cast<unsigned char>(input[in + 1]);
        const unsigned b2 = static_cast<unsigned char>(input[in + 2]);
        const unsigned triple = (b0 << 16) | (b1 << 8) | b2;
        output[out++] = constexpr_encode_char((triple >> 18) & 0x3Fu, options.alphabet);
        output[out++] = constexpr_encode_char((triple >> 12) & 0x3Fu, options.alphabet);
        output[out++] = constexpr_encode_char((triple >> 6) & 0x3Fu, options.alphabet);
        output[out++] = constexpr_encode_char(triple & 0x3Fu, options.alphabet);
        in += 3;
    }

    const std::size_t rem = input.size() - in;
    if (rem == 1) {
        const unsigned b0 = static_cast<unsigned char>(input[in]);
        output[out++] = constexpr_encode_char((b0 >> 2) & 0x3Fu, options.alphabet);
        output[out++] = constexpr_encode_char((b0 & 0x03u) << 4, options.alphabet);
        if (options.padded) {
            output[out++] = '=';
            output[out++] = '=';
        }
    } else if (rem == 2) {
        const unsigned b0 = static_cast<unsigned char>(input[in]);
        const unsigned b1 = static_cast<unsigned char>(input[in + 1]);
        output[out++] = constexpr_encode_char((b0 >> 2) & 0x3Fu, options.alphabet);
        output[out++] = constexpr_encode_char(((b0 & 0x03u) << 4) | (b1 >> 4), options.alphabet);
        output[out++] = constexpr_encode_char((b1 & 0x0Fu) << 2, options.alphabet);
        if (options.padded) output[out++] = '=';
    }
    return required;
}

[[nodiscard]] constexpr std::size_t constexpr_decode_into(std::span<char> output,
                                                          std::string_view input,
                                                          const DecodeOptions& options) {
    const ConstexprDecodePlan plan = constexpr_make_decode_plan(input, options.padding);
    if (plan.error != ErrorCode::Ok) {
        throw Error(plan.error, plan.error_index, "base64: invalid input");
    }
    const ConstexprCheck check = constexpr_check_payload(input, plan, options);
    if (check.error != ErrorCode::Ok) {
        throw Error(check.error, check.index, "base64: invalid input");
    }
    if (output.size() < plan.output_size) {
        throw Error(ErrorCode::OutputTooSmall, npos, "base64: output buffer too small");
    }

    const std::size_t data_len = plan.data_len;
    std::size_t in = 0;
    std::size_t out = 0;
    while (in + 4 <= data_len) {
        const int v0 = constexpr_decode_char(static_cast<unsigned char>(input[in]), options.alphabet);
        const int v1 = constexpr_decode_char(static_cast<unsigned char>(input[in + 1]), options.alphabet);
        const int v2 = constexpr_decode_char(static_cast<unsigned char>(input[in + 2]), options.alphabet);
        const int v3 = constexpr_decode_char(static_cast<unsigned char>(input[in + 3]), options.alphabet);
        output[out++] = static_cast<char>((v0 << 2) | (v1 >> 4));
        output[out++] = static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2));
        output[out++] = static_cast<char>(((v2 & 0x03) << 6) | v3);
        in += 4;
    }
    const std::size_t rem = data_len - in;
    if (rem == 2) {
        const int v0 = constexpr_decode_char(static_cast<unsigned char>(input[in]), options.alphabet);
        const int v1 = constexpr_decode_char(static_cast<unsigned char>(input[in + 1]), options.alphabet);
        output[out++] = static_cast<char>((v0 << 2) | (v1 >> 4));
    } else if (rem == 3) {
        const int v0 = constexpr_decode_char(static_cast<unsigned char>(input[in]), options.alphabet);
        const int v1 = constexpr_decode_char(static_cast<unsigned char>(input[in + 1]), options.alphabet);
        const int v2 = constexpr_decode_char(static_cast<unsigned char>(input[in + 2]), options.alphabet);
        output[out++] = static_cast<char>((v0 << 2) | (v1 >> 4));
        output[out++] = static_cast<char>(((v1 & 0x0F) << 4) | (v2 >> 2));
    }
    return plan.output_size;
}

[[nodiscard]] constexpr std::string constexpr_encode_string(std::string_view input,
                                                           const EncodeOptions& options) {
    const std::size_t required = encoded_size(input.size(), options.padded);
    std::string output(required, '\0');
    if (required != 0) {
        const std::span<char> buffer(output.data(), output.size());
        const std::size_t written = constexpr_encode_into(buffer, input, options);
        if (written != required) {
            throw Error(ErrorCode::InvalidLength, npos, "base64: unexpected encode size");
        }
    }
    return output;
}

[[nodiscard]] constexpr std::string constexpr_decode_string(std::string_view input,
                                                           const DecodeOptions& options) {
    const ConstexprDecodePlan plan = constexpr_make_decode_plan(input, options.padding);
    if (plan.error != ErrorCode::Ok) {
        throw Error(plan.error, plan.error_index, "base64: invalid input");
    }
    std::string output(plan.output_size, '\0');
    const std::span<char> buffer(output.data(), output.size());
    const std::size_t written = constexpr_decode_into(buffer, input, options);
    if (written != plan.output_size) {
        throw Error(ErrorCode::InvalidLength, npos, "base64: unexpected decode size");
    }
    return output;
}

} // namespace detail

/// Encode arbitrary bytes. Never fails for valid options; throws std::bad_alloc only.
/// Also usable in constant expressions under C++20 constexpr std::string support.
constexpr std::string encode(std::string_view input, EncodeOptions options = {}) {
    if (std::is_constant_evaluated()) return detail::constexpr_encode_string(input, options);
    return detail::encode_runtime(input, options);
}

/// Encode into a caller-provided buffer. Returns the number of characters written.
/// Throws Error(OutputTooSmall) if output.size() < encoded_size(input.size(), options.padded).
/// Also usable in constant expressions with std::array/span buffers.
constexpr std::size_t encode_into(std::span<char> output, std::string_view input,
                                  EncodeOptions options = {}) {
    if (std::is_constant_evaluated()) return detail::constexpr_encode_into(output, input, options);
    return detail::encode_into_runtime(output, input, options);
}

/// Decode and validate Base64. Throws Error on malformed input.
/// Also usable in constant expressions under C++20 constexpr std::string support.
constexpr std::string decode(std::string_view input, DecodeOptions options = {}) {
    if (std::is_constant_evaluated()) return detail::constexpr_decode_string(input, options);
    return detail::decode_runtime(input, options);
}


/// Decode into a caller-provided buffer. Returns the number of bytes written.
/// The output buffer must not alias the input. On failure its contents are unspecified.
/// Input errors take precedence over OutputTooSmall.
/// Also usable in constant expressions with std::array/span buffers.
constexpr std::size_t decode_into(std::span<char> output, std::string_view input,
                                  DecodeOptions options = {}) {
    if (std::is_constant_evaluated()) return detail::constexpr_decode_into(output, input, options);
    return detail::decode_into_runtime(output, input, options);
}

/// Non-throwing validity check. Equivalent to whether decode() would succeed.
/// Also usable in constant expressions.
constexpr bool validate(std::string_view input, DecodeOptions options = {}) noexcept {
    if (std::is_constant_evaluated()) return detail::constexpr_validate(input, options);
    return detail::validate_runtime(input, options);
}

} // namespace base64_avx2