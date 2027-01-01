// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// base64-avx2 2.x: the compiled library requires AVX2 instructions and an
// AVX2-capable CPU. No runtime CPU detection or scalar fallback is performed.
#pragma once

#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

// Exception mode contract: the compiled library and every translation unit
// including this header must agree. Mixing exception modes is undefined
// behavior, so mismatched compiler settings are rejected here.
#if defined(BASE64_AVX2_NO_EXCEPTIONS) && \
    (BASE64_AVX2_NO_EXCEPTIONS != 0) && (BASE64_AVX2_NO_EXCEPTIONS != 1)
#  error "base64-avx2: BASE64_AVX2_NO_EXCEPTIONS must be 0 or 1."
#endif

#if defined(BASE64_AVX2_NO_EXCEPTIONS) && BASE64_AVX2_NO_EXCEPTIONS
#  if defined(__cpp_exceptions) || defined(__EXCEPTIONS) || defined(_CPPUNWIND)
#    error "base64-avx2: BASE64_AVX2_NO_EXCEPTIONS=1 conflicts with enabled C++ exceptions. Disable exceptions or use the matching library build."
#  endif
#else
#  if !defined(__cpp_exceptions) && !defined(__EXCEPTIONS) && !defined(_CPPUNWIND)
#    error "base64-avx2: BASE64_AVX2_NO_EXCEPTIONS=1 is required when C++ exceptions are disabled. Build and consume the library with the same exception mode."
#  endif
#endif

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

inline constexpr int version_major = 2;
inline constexpr int version_minor = 0;
inline constexpr int version_patch = 0;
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
    InvalidAlphabet, ///< Unknown Alphabet enumerator; index() is npos.
};

/// Base class for all failures reported by this library.
///
/// index() is the zero-based input byte offset for input errors, and npos for
/// OutputTooSmall and InvalidAlphabet. An unknown Alphabet enumerator is
/// rejected before any input, padding, or output-buffer checks. Structural
/// length/padding errors are reported before character errors; otherwise the
/// first offending byte is reported.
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

/// When the library is built with BASE64_AVX2_NO_EXCEPTIONS=1, the throwing
/// entry points below terminate the process on any error, while validate()
/// remains non-throwing. Do not mix translation units built with different
/// exception modes.

/// Encode arbitrary bytes. Throws Error(InvalidAlphabet) for an unknown
/// alphabet, std::bad_alloc on allocation failure, and nothing else.
BASE64_AVX2_API std::string encode(std::string_view input, EncodeOptions options = {});

/// Encode into a caller-provided buffer. Returns the number of characters written.
/// The output buffer must not alias the input.
/// Throws Error(InvalidAlphabet) for an unknown alphabet, or Error(OutputTooSmall)
/// if output.size() < encoded_size(input.size(), options.padded).
BASE64_AVX2_API std::size_t encode_into(std::span<char> output, std::string_view input,
                                         EncodeOptions options = {});

/// Decode and validate Base64. Throws Error(InvalidAlphabet) for an unknown
/// alphabet, or Error on malformed input.
BASE64_AVX2_API std::string decode(std::string_view input, DecodeOptions options = {});

/// Decode into a caller-provided buffer. Returns the number of bytes written.
/// The output buffer must not alias the input. On failure its contents are unspecified.
/// Invalid options and input errors take precedence over OutputTooSmall.
BASE64_AVX2_API std::size_t decode_into(std::span<char> output, std::string_view input,
                                         DecodeOptions options = {});

/// Non-throwing validity check. Equivalent to whether decode() would succeed;
/// returns false for an unknown Alphabet enumerator.
BASE64_AVX2_API bool validate(std::string_view input, DecodeOptions options = {}) noexcept;

/// Number of output characters for an input of input_size bytes. Saturates at
/// std::numeric_limits<std::size_t>::max() if the mathematical result is not
/// representable; a saturated value cannot be used as an allocation size.
[[nodiscard]] inline constexpr std::size_t encoded_size(std::size_t input_size,
                                                         bool padded = true) noexcept {
    constexpr std::size_t max = std::numeric_limits<std::size_t>::max();
    const std::size_t full = input_size / 3;
    const std::size_t rem = input_size % 3;
    if (full > max / 4) return max;
    const std::size_t base = full * 4;
    if (rem == 0) return base;
    const std::size_t tail = padded ? 4 : rem + 1;
    return base > max - tail ? max : base + tail;
}

/// Upper bound on decoded bytes for an input of input_size characters. It never
/// exceeds input_size, so it cannot overflow; the defensive checks saturate at
/// std::numeric_limits<std::size_t>::max() nonetheless.
[[nodiscard]] inline constexpr std::size_t decoded_size_max(std::size_t input_size) noexcept {
    constexpr std::size_t max = std::numeric_limits<std::size_t>::max();
    const std::size_t full = input_size / 4;
    const std::size_t rem = input_size % 4;
    if (full > max / 3) return max;
    const std::size_t base = full * 3;
    const std::size_t extra = rem == 2 ? 1 : rem == 3 ? 2 : 0;
    return base > max - extra ? max : base + extra;
}

} // namespace base64_avx2
