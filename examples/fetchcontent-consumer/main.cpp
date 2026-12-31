// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include <base64_avx2.hpp>

#include <cstdio>
#include <string>

int main() {
    const std::string encoded = base64_avx2::encode("fetched via FetchContent");
    const std::string decoded = base64_avx2::decode(encoded);
    if (decoded != "fetched via FetchContent") return 1;
    std::printf("%s (base64-avx2 %s)\n", encoded.c_str(),
                std::string(base64_avx2::version).c_str());
    return 0;
}
