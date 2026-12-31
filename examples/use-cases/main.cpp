// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE
// Professional integration scenarios for base64_avx2.

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

// JWT compact serialization segments use URL-safe base64 without padding.
constexpr base64_avx2::DecodeOptions kTokenDecodeOptions{
    base64_avx2::Alphabet::UrlSafe,
    base64_avx2::DecodePadding::Omitted,
    true,
};

std::string encode_token_segment(std::string_view json) {
    return base64_avx2::encode(json, {base64_avx2::Alphabet::UrlSafe, false});
}

std::optional<std::string> decode_token_segment(std::string_view segment) {
    if (!base64_avx2::validate(segment, kTokenDecodeOptions)) {
        return std::nullopt;
    }
    return base64_avx2::decode(segment, kTokenDecodeOptions);
}

// HTTP Basic authentication credentials use the Standard alphabet and padding.
std::string make_basic_auth(std::string_view username, std::string_view password) {
    std::string credentials;
    credentials.reserve(username.size() + 1 + password.size());
    credentials.append(username);
    credentials.push_back(':');
    credentials.append(password);
    return "Basic " + base64_avx2::encode(credentials);
}

std::optional<std::string> parse_basic_auth(std::string_view header) {
    constexpr std::string_view kPrefix = "Basic ";
    if (!header.starts_with(kPrefix)) {
        return std::nullopt;
    }
    const std::string_view encoded = header.substr(kPrefix.size());
    // Default decode options: Standard alphabet, required padding, canonical.
    if (!base64_avx2::validate(encoded)) {
        return std::nullopt;
    }
    return base64_avx2::decode(encoded);
}

// Telemetry frames are binary payloads; reuse caller-owned buffers on the hot path.
std::string encode_frame(std::span<const std::uint8_t> frame) {
    const std::string_view bytes(reinterpret_cast<const char*>(frame.data()), frame.size());
    std::string encoded(base64_avx2::encoded_size(bytes.size()), '\0');
    const std::size_t written =
        base64_avx2::encode_into(std::span<char>(encoded.data(), encoded.size()), bytes);
    encoded.resize(written);
    return encoded;
}

std::optional<std::string> decode_frame(std::string_view encoded) {
    const base64_avx2::DecodeOptions options{};
    if (!base64_avx2::validate(encoded, options)) {
        return std::nullopt;
    }
    std::string decoded(base64_avx2::decoded_size_max(encoded.size()), '\0');
    const std::size_t written =
        base64_avx2::decode_into(std::span<char>(decoded.data(), decoded.size()), encoded, options);
    decoded.resize(written);
    return decoded;
}

bool run_jwt_scenario() {
    const std::string segment = encode_token_segment(R"({"alg":"HS256","typ":"JWT"})");
    const auto restored = decode_token_segment(segment);
    const bool round_trip = restored && *restored == R"({"alg":"HS256","typ":"JWT"})";
    const bool rejects_padding = !decode_token_segment(segment + "=").has_value();
    std::cout << "JWT segment: " << segment << '\n';
    return round_trip && rejects_padding;
}

bool run_basic_auth_scenario() {
    const std::string header = make_basic_auth("service-account", "correct horse battery staple");
    const auto credentials = parse_basic_auth(header);
    const bool round_trip =
        credentials && *credentials == "service-account:correct horse battery staple";
    const bool rejects_wrong_scheme = !parse_basic_auth("Bearer dXNlcjpwYXNz").has_value();
    const bool rejects_invalid_base64 = !parse_basic_auth("Basic !!!=").has_value();
    std::cout << "Authorization: " << header << '\n';
    return round_trip && rejects_wrong_scheme && rejects_invalid_base64;
}

bool run_binary_frame_scenario() {
    std::vector<std::uint8_t> frame(4096);
    for (std::size_t i = 0; i < frame.size(); ++i) {
        frame[i] = static_cast<std::uint8_t>((i * 131u + 17u) & 0xFFu);
    }
    const std::string encoded = encode_frame(frame);
    const auto decoded = decode_frame(encoded);
    if (!decoded || decoded->size() != frame.size()) {
        return false;
    }
    for (std::size_t i = 0; i < frame.size(); ++i) {
        if (static_cast<std::uint8_t>((*decoded)[i]) != frame[i]) {
            return false;
        }
    }
    std::cout << "Frame: " << frame.size() << " bytes -> " << encoded.size()
              << " base64 characters\n";
    return true;
}

bool run_error_scenario() {
    // Untrusted input can be rejected without exceptions.
    const std::string_view bad = "YWJ!";
    if (base64_avx2::validate(bad)) {
        return false;
    }

    // For diagnostics, decode() reports the exact error code and byte offset.
    try {
        base64_avx2::decode(bad);
        return false;
    } catch (const base64_avx2::Error& error) {
        if (error.code() != base64_avx2::ErrorCode::InvalidCharacter || error.index() != 3) {
            return false;
        }
        std::cout << "Rejected at byte " << error.index() << ": " << error.what() << '\n';
    }

    // A too-small destination fails before writing to the caller's buffer.
    std::string tiny(2, '\0');
    try {
        base64_avx2::decode_into(std::span<char>(tiny.data(), tiny.size()), "aGVsbG8=");
        return false;
    } catch (const base64_avx2::Error& error) {
        if (error.code() != base64_avx2::ErrorCode::OutputTooSmall ||
            error.index() != base64_avx2::npos) {
            return false;
        }
    }
    return true;
}

} // namespace

int main() {
    const bool ok = run_jwt_scenario() && run_basic_auth_scenario() &&
                    run_binary_frame_scenario() && run_error_scenario();
    if (!ok) {
        std::cerr << "use-case example failed\n";
        return 1;
    }
    return 0;
}
