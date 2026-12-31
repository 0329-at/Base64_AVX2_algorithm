// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "kernel.hpp"

#include <string>
#include <utility>

namespace base64_avx2 {
namespace {

[[nodiscard]] std::string to_string(std::size_t value) {
    return std::to_string(value);
}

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

[[noreturn]] void throw_decode_error(const detail::DecodeResult& result,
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
                    "base64: invalid input length " + to_string(input.size()) + " ("
                        + reason + ")");
    }
    case ErrorCode::InvalidCharacter: {
        const auto byte = static_cast<unsigned char>(input[result.error_index]);
        throw Error(ErrorCode::InvalidCharacter, result.error_index,
                    "base64: invalid character '" + char_repr(byte) + "' at position "
                        + to_string(result.error_index));
    }
    case ErrorCode::InvalidPadding:
        throw Error(ErrorCode::InvalidPadding, result.error_index,
                    "base64: invalid padding at position "
                        + to_string(result.error_index));
    case ErrorCode::NonCanonical:
        throw Error(ErrorCode::NonCanonical, result.error_index,
                    "base64: non-canonical trailing bits at position "
                        + to_string(result.error_index));
    case ErrorCode::OutputTooSmall:
        throw Error(ErrorCode::OutputTooSmall, npos,
                    "base64: output buffer too small (required " + to_string(result.required)
                        + " bytes, got " + to_string(capacity) + ")");
    case ErrorCode::Ok:
        break;
    }
    throw Error(ErrorCode::InvalidLength, npos, "base64: unexpected internal decoder state");
}

} // namespace

Error::Error(ErrorCode code, std::size_t index, std::string message)
    : std::invalid_argument(std::move(message)), code_(code), index_(index) {}

Error::~Error() noexcept = default;

std::string encode(std::string_view input, EncodeOptions options) {
    const std::size_t size = encoded_size(input.size(), options.padded);
    std::string output(size, '\0');
    if (size == 0) return output;
    detail::encode_avx2(std::span<char>(output.data(), output.size()), input, options);
    return output;
}

std::string decode(std::string_view input, DecodeOptions options) {
    if (input.empty()) return {};

    const detail::DecodePlan plan = detail::make_decode_plan(input, options.padding);
    if (!plan.ok()) {
        detail::DecodeResult result{};
        result.error = plan.error;
        result.error_index = plan.error_index;
        throw_decode_error(result, input, options, 0);
    }

    std::string output(plan.output_size, '\0');
    const detail::DecodeResult result =
        detail::decode_avx2_with_plan(output.data(), output.size(), input, options, plan);
    if (!result.ok()) throw_decode_error(result, input, options, output.size());
    output.resize(result.written);
    return output;
}

namespace detail {

std::size_t encode_into_runtime(std::span<char> output, std::string_view input,
                                EncodeOptions options) {
    const std::size_t required = encoded_size(input.size(), options.padded);
    if (output.size() < required) {
        throw Error(ErrorCode::OutputTooSmall, npos,
                    "base64: output buffer too small (required " + to_string(required)
                        + " bytes, got " + to_string(output.size()) + ")");
    }
    if (required == 0) return 0;
    return encode_avx2(output, input, options);
}

std::size_t decode_into_runtime(std::span<char> output, std::string_view input,
                                DecodeOptions options) {
    const DecodeResult result = decode_avx2(output.data(), output.size(), input, options);
    if (!result.ok()) throw_decode_error(result, input, options, output.size());
    return result.written;
}

bool validate_runtime(std::string_view input, DecodeOptions options) noexcept {
    return validate_avx2(input, options).ok();
}

} // namespace detail

} // namespace base64_avx2
