// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

std::string random_bytes(std::mt19937& rng, std::size_t length) {
    std::string data(length, '\0');
    for (char& byte : data) byte = static_cast<char>(rng() & 0xFFu);
    return data;
}

std::vector<std::string> base_valid_encodings() {
    std::vector<std::string> originals;
    for (const char* text : {"Zg==", "Zm8=", "Zm9v", "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy"}) {
        originals.emplace_back(text);
    }
    for (const std::size_t length : {std::size_t{1}, std::size_t{2}, std::size_t{3},
                                     std::size_t{17}, std::size_t{25}, std::size_t{31},
                                     std::size_t{32}, std::size_t{33}, std::size_t{48}}) {
        const std::string data = testhelp::pattern_bytes(length, 0x3300u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            originals.push_back(base64_avx2::encode(data, {alphabet, true}));
            originals.push_back(base64_avx2::encode(data, {alphabet, false}));
        }
    }
    return originals;
}

} // namespace

TEST(Mutation, ReplaceEveryPositionWithStructuralCharacters) {
    const std::vector<std::string> originals = base_valid_encodings();
    const char replacements[] = {'$', '=', ' ', '\0'};
    for (const std::string& original : originals) {
        for (std::size_t position = 0; position < original.size(); ++position) {
            for (const char replacement : replacements) {
                std::string mutant = original;
                mutant[position] = replacement;
                for (const testhelp::DecodeVariation& variation :
                     testhelp::all_decode_variations()) {
                    CHECK_DECODE_CTX(mutant, variation.alphabet, variation.padding,
                                     variation.canonical, "single-position replacement");
                }
            }
        }
    }
}

TEST(Mutation, InsertDeleteAndTruncateAtEveryPosition) {
    const std::vector<std::string> originals = base_valid_encodings();
    for (const std::string& original : originals) {
        std::vector<std::string> mutants;
        for (std::size_t position = 0; position <= original.size(); ++position) {
            for (const char inserted : {'A', '=', '$'}) {
                std::string mutant = original;
                mutant.insert(mutant.begin() + static_cast<std::ptrdiff_t>(position), inserted);
                mutants.push_back(std::move(mutant));
            }
            std::string truncated = original.substr(0, position);
            mutants.push_back(std::move(truncated));
            if (position < original.size()) {
                std::string erased = original;
                erased.erase(erased.begin() + static_cast<std::ptrdiff_t>(position));
                mutants.push_back(std::move(erased));
            }
        }
        for (const std::string& mutant : mutants) {
            for (const testhelp::DecodeVariation& variation : testhelp::all_decode_variations()) {
                CHECK_DECODE_CTX(mutant, variation.alphabet, variation.padding,
                                 variation.canonical, "insert/delete/truncate mutation");
            }
        }
    }
}

TEST(Mutation, EveryPrefixOfValidEncoding) {
    for (const std::size_t length : {std::size_t{1}, std::size_t{2}, std::size_t{3},
                                     std::size_t{4}, std::size_t{5}, std::size_t{6},
                                     std::size_t{7}, std::size_t{8}, std::size_t{25},
                                     std::size_t{32}}) {
        const std::string data = testhelp::pattern_bytes(length, 0x3400u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                for (std::size_t prefix = 0; prefix <= encoded.size(); ++prefix) {
                    const std::string truncated = encoded.substr(0, prefix);
                    for (const testhelp::DecodeVariation& variation :
                         testhelp::all_decode_variations()) {
                        CHECK_DECODE_CTX(truncated, variation.alphabet, variation.padding,
                                         variation.canonical, "truncated prefix");
                    }
                }
            }
        }
    }
}

TEST(Mutation, SingleBitFlips) {
    const std::string data = testhelp::pattern_bytes(12, 0x3500u);
    for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
        for (const bool padded : {true, false}) {
            const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
            for (std::size_t position = 0; position < encoded.size(); ++position) {
                for (int bit = 0; bit < 8; ++bit) {
                    std::string mutant = encoded;
                    mutant[position] =
                        static_cast<char>(static_cast<unsigned char>(mutant[position]) ^ (1u << bit));
                    for (const testhelp::DecodeVariation& variation :
                         testhelp::all_decode_variations()) {
                        CHECK_DECODE_CTX(mutant, variation.alphabet, variation.padding,
                                         variation.canonical, "single bit flip");
                    }
                }
            }
        }
    }
}

TEST(Mutation, RandomMutatedEncodings) {
    std::mt19937 rng(0x5EED0005u);
    const std::string alphabet_text =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int iteration = 0; iteration < 300; ++iteration) {
        const std::string data = random_bytes(rng, rng() % 70);
        const base64_avx2::Alphabet alphabet = (rng() % 2 == 0) ? Standard : UrlSafe;
        const bool padded = (rng() % 2 == 0);
        std::string mutant = base64_avx2::encode(data, {alphabet, padded});
        const unsigned mutations = 1 + static_cast<unsigned>(rng() % 4);
        for (unsigned step = 0; step < mutations; ++step) {
            switch (rng() % 7) {
            case 0:
                if (!mutant.empty()) mutant[rng() % mutant.size()] = static_cast<char>(rng() & 0xFFu);
                break;
            case 1:
                if (!mutant.empty()) {
                    mutant[rng() % mutant.size()] = alphabet_text[rng() % alphabet_text.size()];
                }
                break;
            case 2:
                mutant.insert(
                    mutant.begin() + static_cast<std::ptrdiff_t>(rng() % (mutant.size() + 1)),
                    static_cast<char>(rng() & 0xFFu));
                break;
            case 3:
                if (!mutant.empty()) {
                    mutant.erase(mutant.begin() +
                                 static_cast<std::ptrdiff_t>(rng() % mutant.size()));
                }
                break;
            case 4:
                mutant.push_back('=');
                break;
            case 5:
                if (!mutant.empty()) mutant.resize(rng() % mutant.size());
                break;
            default:
                if (mutant.size() >= 2) {
                    const std::size_t a = rng() % mutant.size();
                    const std::size_t b = rng() % mutant.size();
                    std::swap(mutant[a], mutant[b]);
                }
                break;
            }
        }
        for (const testhelp::DecodeVariation& variation : testhelp::all_decode_variations()) {
            CHECK_DECODE_CTX(mutant, variation.alphabet, variation.padding, variation.canonical,
                             "random mutation chain");
        }
    }
}
