// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Independent correctness evidence: precomputed vectors and digests that were
// generated offline with the CPython standard library (base64, hashlib) by
// tests/support/generate_precomputed_vectors.py. No Python is used at test
// runtime; the oracle data lives in tests/support/precomputed_vectors.hpp.

#include "support/precomputed_vectors.hpp"
#include "support/ref_base64.hpp"
#include "support/sha256.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

unsigned hex_digit(char c) {
    if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<unsigned>(c - 'a' + 10);
    return 0xFFu;
}

std::string hex_to_bytes(std::string_view hex) {
    REQUIRE(hex.size() % 2 == 0);
    std::string out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const unsigned high = hex_digit(hex[i]);
        const unsigned low = hex_digit(hex[i + 1]);
        REQUIRE(high < 16u);
        REQUIRE(low < 16u);
        out.push_back(static_cast<char>((high << 4) | low));
    }
    return out;
}

struct Form {
    base64_avx2::Alphabet alphabet;
    bool padded;
    std::string_view expected;
};

Form form_for(const precomputed::PythonVector& vector, std::size_t index) {
    switch (index) {
    case 0: return Form{Standard, true, vector.standard_padded};
    case 1: return Form{Standard, false, vector.standard_unpadded};
    case 2: return Form{UrlSafe, true, vector.urlsafe_padded};
    default: return Form{UrlSafe, false, vector.urlsafe_unpadded};
    }
}

} // namespace

TEST(PrecomputedVectors, PythonEncodingsMatchLibraryAndReference) {
    int vectors = 0;
    for (const precomputed::PythonVector& vector : precomputed::kPythonVectors) {
        const std::string input = hex_to_bytes(vector.hex_input);
        for (std::size_t index = 0; index < 4; ++index) {
            const Form form = form_for(vector, index);
            const std::string expected(form.expected);
            const std::string ctx = testhelp::encode_context(form.alphabet, form.padded) +
                                    " input_hex=" + std::string(vector.hex_input.substr(0, 64));
            // Both the library and the in-repo reference must agree with CPython base64.
            EXPECT_EQ(ref::encode(input, form.alphabet, form.padded), expected) << ctx;
            EXPECT_EQ(base64_avx2::encode(input, {form.alphabet, form.padded}), expected) << ctx;
            EXPECT_EQ(base64_avx2::encoded_size(input.size(), form.padded), expected.size()) << ctx;
            CHECK_ENCODE_CTX(input, form.alphabet, form.padded, "python-precomputed encoding");
        }
        ++vectors;
    }
    EXPECT_GE(vectors, 100);
}

TEST(PrecomputedVectors, PythonEncodingsDecodeBackToOriginalBytes) {
    int decoded_forms = 0;
    for (const precomputed::PythonVector& vector : precomputed::kPythonVectors) {
        const std::string input = hex_to_bytes(vector.hex_input);
        for (std::size_t index = 0; index < 4; ++index) {
            const Form form = form_for(vector, index);
            const std::string expected_string(form.expected);
            const base64_avx2::DecodePadding matching = form.padded ? Required : Omitted;
            const base64_avx2::DecodeOptions matching_options{form.alphabet, matching, true};
            const std::string ctx = testhelp::encode_context(form.alphabet, form.padded) +
                                    " encoded=" + testfw::describe(expected_string);
            EXPECT_TRUE(base64_avx2::validate(expected_string, matching_options)) << ctx;
            EXPECT_EQ(base64_avx2::decode(expected_string, matching_options), input) << ctx;
            EXPECT_EQ(base64_avx2::decode(expected_string, {form.alphabet, Optional, true}), input)
                << ctx;
            // Every form must also satisfy the full four-way differential harness.
            CHECK_DECODE_ALL(expected_string);
            ++decoded_forms;
        }
    }
    EXPECT_GE(decoded_forms, 400);
}

TEST(PrecomputedVectors, Sha256KnownAnswerVectors) {
    // FIPS 180-4 / NIST CAVP known answers, cross-checked with Python hashlib.
    EXPECT_EQ(testsupport::sha256_hex(""),
              std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    EXPECT_EQ(testsupport::sha256_hex("abc"),
              std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    EXPECT_EQ(testsupport::sha256_hex(
                  "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
              std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    EXPECT_EQ(testsupport::sha256_hex(std::string(1000000, 'a')),
              std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

TEST(PrecomputedVectors, LargeEncodingsMatchPythonSha256Digests) {
    struct Entry {
        base64_avx2::Alphabet alphabet;
        bool padded;
        std::string_view digest;
    };
    for (const precomputed::DigestVector& vector : precomputed::kDigestVectors) {
        const std::string input = testhelp::pattern_bytes(vector.size, vector.seed);
        const std::string size_ctx = " size=" + std::to_string(vector.size) +
                                     " seed=0x" + std::to_string(vector.seed);
        EXPECT_EQ(testsupport::sha256_hex(input), std::string(vector.sha256_input))
            << "pattern generator mismatch" << size_ctx;
        const Entry entries[4] = {
            {Standard, true, vector.sha256_standard_padded},
            {Standard, false, vector.sha256_standard_unpadded},
            {UrlSafe, true, vector.sha256_urlsafe_padded},
            {UrlSafe, false, vector.sha256_urlsafe_unpadded},
        };
        for (const Entry& entry : entries) {
            const std::string ctx =
                testhelp::encode_context(entry.alphabet, entry.padded) + size_ctx;
            const base64_avx2::EncodeOptions options{entry.alphabet, entry.padded};
            const std::string encoded = base64_avx2::encode(input, options);
            EXPECT_EQ(encoded.size(), base64_avx2::encoded_size(input.size(), entry.padded)) << ctx;
            EXPECT_EQ(testsupport::sha256_hex(encoded), std::string(entry.digest))
                << "encode() differs from Python-precomputed digest" << ctx;

            // encode_into with exact capacity must produce the same bytes.
            std::string buffer(encoded.size(), '\0');
            const std::size_t written =
                base64_avx2::encode_into(std::span<char>(buffer.data(), buffer.size()), input, options);
            EXPECT_EQ(written, encoded.size()) << ctx;
            EXPECT_EQ(testsupport::sha256_hex(buffer), std::string(entry.digest))
                << "encode_into() differs from Python-precomputed digest" << ctx;

            // Decoding must recover the original bytes and satisfy validate().
            const base64_avx2::DecodePadding matching = entry.padded ? Required : Omitted;
            const base64_avx2::DecodeOptions matching_options{entry.alphabet, matching, true};
            EXPECT_TRUE(base64_avx2::validate(encoded, matching_options)) << ctx;
            EXPECT_EQ(testsupport::sha256_hex(base64_avx2::decode(encoded, matching_options)),
                      std::string(vector.sha256_input))
                << "decode() output differs from Python-precomputed digest" << ctx;
            EXPECT_EQ(testsupport::sha256_hex(base64_avx2::decode(encoded,
                                                           {entry.alphabet, Optional, true})),
                      std::string(vector.sha256_input))
                << "Optional decode() output differs from Python-precomputed digest" << ctx;

            std::string decoded(input.size(), '\xCD');
            const std::size_t decoded_written = base64_avx2::decode_into(
                std::span<char>(decoded.data(), decoded.size()), encoded, matching_options);
            EXPECT_EQ(decoded_written, input.size()) << ctx;
            EXPECT_EQ(testsupport::sha256_hex(decoded), std::string(vector.sha256_input))
                << "decode_into() output differs from Python-precomputed digest" << ctx;
        }
    }
}
