// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "kernel.hpp"

#include <cstdlib>
#include <string>
#include <utility>

namespace base64_avx2 {
namespace {

[[noreturn]] void report_invalid_alphabet() {
#if defined(BASE64_AVX2_NO_EXCEPTIONS) && BASE64_AVX2_NO_EXCEPTIONS
    std::abort();
#else
    throw Error(ErrorCode::InvalidAlphabet, npos, "base64: invalid alphabet enumerator");
#endif
}

[[noreturn]] void report_output_too_small([[maybe_unused]] std::size_t required,
                                          [[maybe_unused]] std::size_t capacity) {
#if defined(BASE64_AVX2_NO_EXCEPTIONS) && BASE64_AVX2_NO_EXCEPTIONS
    std::abort();
#else
    throw Error(ErrorCode::OutputTooSmall, npos,
                "base64: output buffer too small (required " + std::to_string(required) +
                    " bytes, got " + std::to_string(capacity) + ")");
#endif
}

#if defined(BASE64_AVX2_NO_EXCEPTIONS) && BASE64_AVX2_NO_EXCEPTIONS
[[noreturn]] void report_decode_error([[maybe_unused]] const detail::DecodeResult& result,
                                      [[maybe_unused]] std::string_view input,
                                      [[maybe_unused]] const DecodeOptions& options,
                                      [[maybe_unused]] std::size_t capacity) {
    std::abort();
}
#else
[[nodiscard]] std::string char_repr(unsigned char byte) {
    if (byte >= 0x20 && byte < 0x7F && byte != static_cast<unsigned char>('\\') &&
        byte != static_cast<unsigned char>('\'')) {
        return std::string(1, static_cast<char>(byte));
    }
    constexpr char hex[] = "0123456789abcdef";
    std::string result = "\\x";
    result.push_back(hex[byte >> 4]);
    result.push_back(hex[byte & 0x0F]);
    return result;
}

[[noreturn]] void report_decode_error(const detail::DecodeResult& result,
                                      std::string_view input,
                                      const DecodeOptions& options,
                                      std::size_t capacity) {
    switch (result.error) {
    case ErrorCode::InvalidLength: {
        std::string reason;
        if (options.padding == DecodePadding::Required) {
            reason = "must be a multiple of 4";
        } else if (options.padding == DecodePadding::Omitted) {
            reason = "length mod 4 must be 0, 2, or 3";
        } else {
            reason = "not valid for the selected padding policy";
        }
        throw Error(ErrorCode::InvalidLength, result.error_index,
                    "base64: invalid input length " + std::to_string(input.size()) + " (" +
                        reason + ")");
    }
    case ErrorCode::InvalidCharacter: {
        const auto byte = static_cast<unsigned char>(input[result.error_index]);
        throw Error(ErrorCode::InvalidCharacter, result.error_index,
                    "base64: invalid character '" + char_repr(byte) + "' at position " +
                        std::to_string(result.error_index));
    }
    case ErrorCode::InvalidPadding:
        throw Error(ErrorCode::InvalidPadding, result.error_index,
                    "base64: invalid padding at position " +
                        std::to_string(result.error_index));
    case ErrorCode::NonCanonical:
        throw Error(ErrorCode::NonCanonical, result.error_index,
                    "base64: non-canonical trailing bits at position " +
                        std::to_string(result.error_index));
    case ErrorCode::OutputTooSmall:
        report_output_too_small(result.required, capacity);
    case ErrorCode::InvalidAlphabet:
        report_invalid_alphabet();
    case ErrorCode::Ok:
        break;
    }
    throw Error(ErrorCode::InvalidLength, npos, "base64: unexpected internal decoder state");
}
#endif

void check_alphabet(Alphabet alphabet) {
    if (!detail::is_valid_alphabet(alphabet)) report_invalid_alphabet();
}

// On Windows x64 the vector encoder saves XMM6-XMM15 in its prologue, so short
// inputs are routed to the small-input kernel before entering it. SysV x64
// treats all XMM registers as caller-saved, so the single-function encoder
// handles every length without a separate dispatch here.
inline std::size_t encode_dispatch(std::span<char> output, std::string_view input,
                                   EncodeOptions options) noexcept {
#if defined(_WIN32)
    if (input.size() < detail::kSmallEncodeLimit) {
        return detail::encode_avx2_small(output, input, options);
    }
#endif
    return detail::encode_avx2(output, input, options);
}

} // namespace

Error::Error(ErrorCode code, std::size_t index, std::string message)
    : std::invalid_argument(std::move(message)), code_(code), index_(index) {}

Error::~Error() noexcept = default;

std::string encode(std::string_view input, EncodeOptions options) {
    check_alphabet(options.alphabet);
    const std::size_t size = encoded_size(input.size(), options.padded);
    std::string output(size, '\0');
    if (size == 0) return output;
    encode_dispatch(std::span<char>(output.data(), output.size()), input, options);
    return output;
}

std::size_t encode_into(std::span<char> output, std::string_view input,
                        EncodeOptions options) {
    check_alphabet(options.alphabet);
    const std::size_t required = encoded_size(input.size(), options.padded);
    if (output.size() < required) report_output_too_small(required, output.size());
    if (required == 0) return 0;
    return encode_dispatch(output, input, options);
}

std::string decode(std::string_view input, DecodeOptions options) {
    check_alphabet(options.alphabet);
    if (input.empty()) return {};

    const detail::DecodePlan plan = detail::make_decode_plan(input, options.padding);
    if (!plan.ok()) {
        detail::DecodeResult result{};
        result.error = plan.error;
        result.error_index = plan.error_index;
        report_decode_error(result, input, options, 0);
    }

    std::string output(plan.output_size, '\0');
    const detail::DecodeResult result =
        detail::decode_avx2_with_plan(output.data(), output.size(), input, options, plan);
    if (!result.ok()) report_decode_error(result, input, options, output.size());
    output.resize(result.written);
    return output;
}

std::size_t decode_into(std::span<char> output, std::string_view input,
                        DecodeOptions options) {
    check_alphabet(options.alphabet);
    const detail::DecodeResult result =
        detail::decode_avx2(output.data(), output.size(), input, options);
    if (!result.ok()) report_decode_error(result, input, options, output.size());
    return result.written;
}

bool validate(std::string_view input, DecodeOptions options) noexcept {
    if (!detail::is_valid_alphabet(options.alphabet)) return false;
    return detail::validate_avx2(input, options).ok();
}

} // namespace base64_avx2
