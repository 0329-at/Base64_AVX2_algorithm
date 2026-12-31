// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include <base64_avx2.hpp>

#include <cstdio>
#include <string>
#include <string_view>

int main() {
    const std::string text = "hello, world!";
    const std::string encoded = base64_avx2::encode(text);
    const std::string decoded = base64_avx2::decode(encoded);
    if (decoded != text) return 1;

    const base64_avx2::EncodeOptions enc{base64_avx2::Alphabet::UrlSafe, false};
    const base64_avx2::DecodeOptions dec{base64_avx2::Alphabet::UrlSafe,
                                    base64_avx2::DecodePadding::Omitted, true};
    const std::string token = base64_avx2::encode("jwt payload", enc);
    if (base64_avx2::decode(token, dec) != "jwt payload") return 1;

    std::string buffer(base64_avx2::encoded_size(text.size()), '\0');
    const std::size_t written = base64_avx2::encode_into(buffer, text);
    buffer.resize(written);
    if (buffer != encoded) return 1;

    std::printf("%s (base64-avx2 %s)\n", encoded.c_str(),
                std::string(base64_avx2::version).c_str());
    return 0;
}
