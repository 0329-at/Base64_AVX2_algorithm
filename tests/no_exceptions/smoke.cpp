// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Smoke test for BASE64_AVX2_NO_EXCEPTIONS=1. When exceptions are disabled the
// full exception-based suite is replaced by this executable. Only successful
// operations and validate() are exercised: error paths of the throwing API
// terminate the process in this mode.

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

namespace {

int failures = 0;

void expect(bool condition, const char* label) {
    if (!condition) {
        std::fprintf(stderr, "no-exceptions smoke failure: %s\n", label);
        ++failures;
    }
}

} // namespace

int main() {
    using enum base64_avx2::Alphabet;
    using enum base64_avx2::DecodePadding;

    const std::string_view text = "hello, base64";
    const std::string encoded = base64_avx2::encode(text);
    expect(encoded == "aGVsbG8sIGJhc2U2NA==", "encode");
    expect(base64_avx2::decode(encoded) == std::string(text), "decode round trip");
    expect(base64_avx2::validate(encoded), "validate accepts canonical padded input");
    expect(base64_avx2::validate("aGVsbG8sIGJhc2U2NA", {Standard, Optional, true}),
           "validate accepts optional unpadded input");
    expect(!base64_avx2::validate("aGVsbG8sIGJhc2U2NA==", {Standard, Omitted, true}),
           "validate rejects padding when omitted");
    expect(!base64_avx2::validate("not base64!"), "validate rejects malformed input");
    expect(!base64_avx2::validate("AAAA", {static_cast<base64_avx2::Alphabet>(9), Required, true}),
           "validate rejects an unknown alphabet");
    expect(!base64_avx2::validate("x", {Standard, static_cast<base64_avx2::DecodePadding>(9), true}),
           "validate rejects an unknown padding enumerator");

    const std::string url_safe = base64_avx2::encode(text, {UrlSafe, false});
    expect(base64_avx2::decode(url_safe, {UrlSafe, Omitted, true}) == std::string(text),
           "url-safe unpadded round trip");

    std::string encoded_buffer(base64_avx2::encoded_size(text.size()), '\0');
    const std::size_t encoded_written = base64_avx2::encode_into(
        std::span<char>(encoded_buffer.data(), encoded_buffer.size()), text);
    expect(encoded_written == encoded.size() && encoded_buffer == encoded, "encode_into");

    std::string decoded_buffer(base64_avx2::decoded_size_max(encoded.size()), '\0');
    const std::size_t decoded_written = base64_avx2::decode_into(
        std::span<char>(decoded_buffer.data(), decoded_buffer.size()), encoded);
    expect(decoded_written == text.size(), "decode_into length");
    decoded_buffer.resize(decoded_written);
    expect(decoded_buffer == text, "decode_into content");

    expect(base64_avx2::version == std::string_view("2.0.0"), "version");
    if (failures != 0) return 1;
    std::puts("base64_avx2 no-exceptions smoke passed");
    return 0;
}
