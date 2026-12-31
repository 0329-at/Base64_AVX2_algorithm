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

    constexpr ErrorCode code() const noexcept { return code_; }
    constexpr std::size_t index() const noexcept { return index_; }

private:
    ErrorCode code_;
    std::size_t index_;
};

/// Encode arbitrary bytes. Never fails for valid options; throws std::bad_alloc only.
BASE64_AVX2_API std::string encode(std::string_view input, EncodeOptions options = {});

/// Encode into a caller-provided buffer. Returns the number of characters written.
/// Throws Error(OutputTooSmall) if output.size() < encoded_size(input.size(), options.padded).
BASE64_AVX2_API std::size_t encode_into(std::span<char> output, std::string_view input,
                                         EncodeOptions options = {});

/// Decode and validate Base64. Throws Error on malformed input.
BASE64_AVX2_API std::string decode(std::string_view input, DecodeOptions options = {});

/// Decode into a caller-provided buffer. Returns the number of bytes written.
/// The output buffer must not alias the input. On failure its contents are unspecified.
/// Input errors take precedence over OutputTooSmall.
BASE64_AVX2_API std::size_t decode_into(std::span<char> output, std::string_view input,
                                         DecodeOptions options = {});

/// Non-throwing validity check. Equivalent to whether decode() would succeed.
BASE64_AVX2_API bool validate(std::string_view input, DecodeOptions options = {}) noexcept;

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


} // namespace base64_avx2
