// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Differential libFuzzer harness. The first input byte selects the alphabet,
// padding policy, canonical mode, padded output, and small-buffer behavior; the
// remaining bytes are passed to both the library and the independent reference
// implementation. Any valid/invalid disagreement, output mismatch, or
// error-code/index mismatch aborts the fuzzer process.

#include "support/ref_base64.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;

[[noreturn]] void fail(const char* message) {
    std::fprintf(stderr, "fuzz invariant failed: %s\n", message);
    std::abort();
}

void check(bool condition, const char* message) {
    if (!condition) fail(message);
}

void check_bytes(std::span<const char> actual, std::string_view expected,
                 const char* message) {
    check(actual.size() == expected.size(), message);
    if (!actual.empty() && std::memcmp(actual.data(), expected.data(), actual.size()) != 0) {
        fail(message);
    }
}

struct DecodeCall {
    bool threw = false;
    bool base64_error = false;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::string value;
};

DecodeCall call_decode(std::string_view input, const base64_avx2::DecodeOptions& options) {
    DecodeCall call;
    try {
        call.value = base64_avx2::decode(input, options);
    } catch (const base64_avx2::Error& error) {
        call.threw = true;
        call.base64_error = true;
        call.code = error.code();
        call.index = error.index();
    } catch (...) {
        fail("decode threw a non-Error exception");
    }
    return call;
}

struct DecodeIntoCall {
    bool threw = false;
    bool base64_error = false;
    base64_avx2::ErrorCode code = base64_avx2::ErrorCode::Ok;
    std::size_t index = base64_avx2::npos;
    std::size_t written = 0;
};

DecodeIntoCall call_decode_into(std::span<char> output, std::string_view input,
                                const base64_avx2::DecodeOptions& options) {
    DecodeIntoCall call;
    try {
        call.written = base64_avx2::decode_into(output, input, options);
    } catch (const base64_avx2::Error& error) {
        call.threw = true;
        call.base64_error = true;
        call.code = error.code();
        call.index = error.index();
    } catch (...) {
        fail("decode_into threw a non-Error exception");
    }
    return call;
}

void check_decode(std::string_view input, const base64_avx2::DecodeOptions& options,
                  bool request_small) {
    const ref::DecodeOutcome expected =
        ref::decode(input, options.alphabet, options.padding, options.canonical);
    check(base64_avx2::validate(input, options) == expected.ok,
          "validate disagrees with the reference");

    const DecodeCall call = call_decode(input, options);
    check(call.threw == !expected.ok, "decode throw/success disagrees with the reference");
    if (!expected.ok) {
        check(call.base64_error, "decode must throw base64_avx2::Error");
        check(call.code == expected.code, "decode error code disagrees with the reference");
        check(call.index == expected.index, "decode error index disagrees with the reference");
    } else {
        check(call.value == expected.output, "decode output disagrees with the reference");
    }

    const std::size_t required = expected.output.size();
    const std::size_t capacity = request_small && required != 0 ? required - 1 : required;
    std::vector<char> buffer(capacity, static_cast<char>(0xA5));
    const DecodeIntoCall into = call_decode_into(
        std::span<char>(buffer.data(), buffer.size()), input, options);
    if (!expected.ok) {
        check(into.threw, "decode_into must reject invalid input");
        check(into.base64_error, "decode_into must throw base64_avx2::Error");
        check(into.code == expected.code,
              "decode_into error code disagrees with the reference");
        check(into.index == expected.index,
              "decode_into error index disagrees with the reference");
    } else if (request_small && required != 0) {
        check(into.threw, "decode_into must reject a short buffer");
        check(into.base64_error, "decode_into short buffer must throw Error");
        check(into.code == base64_avx2::ErrorCode::OutputTooSmall,
              "decode_into short buffer error code");
        check(into.index == base64_avx2::npos, "decode_into short buffer error index");
    } else {
        check(!into.threw, "decode_into failed on valid input");
        check(into.written == required, "decode_into wrote a different length");
        check_bytes(std::span<const char>(buffer.data(), into.written), expected.output,
                    "decode_into output disagrees with the reference");
    }
}

void check_encode(std::string_view payload, const base64_avx2::EncodeOptions& options,
                  bool request_small) {
    const std::string expected = ref::encode(payload, options.alphabet, options.padded);
    const std::size_t required = base64_avx2::encoded_size(payload.size(), options.padded);
    check(required == expected.size(), "encoded_size disagrees with the reference");
    check(base64_avx2::decoded_size_max(payload.size()) == ref::decoded_size_max(payload.size()),
          "decoded_size_max disagrees with the reference");
    check(base64_avx2::encode(payload, options) == expected,
          "encode output disagrees with the reference");

    std::vector<char> buffer(required, '\0');
    const std::size_t written = base64_avx2::encode_into(
        std::span<char>(buffer.data(), buffer.size()), payload, options);
    check(written == required, "encode_into wrote a different length");
    check_bytes(std::span<const char>(buffer.data(), written), expected,
                "encode_into output disagrees with the reference");

    if (request_small && required != 0) {
        std::vector<char> small(required - 1, static_cast<char>(0x5A));
        try {
            base64_avx2::encode_into(std::span<char>(small.data(), small.size()), payload,
                                     options);
            fail("encode_into accepted a short buffer");
        } catch (const base64_avx2::Error& error) {
            check(error.code() == base64_avx2::ErrorCode::OutputTooSmall,
                  "encode_into short buffer error code");
            check(error.index() == base64_avx2::npos, "encode_into short buffer error index");
        } catch (...) {
            fail("encode_into threw a non-Error exception");
        }
        check(small == std::vector<char>(required - 1, static_cast<char>(0x5A)),
              "encode_into modified output after rejecting a short buffer");
    }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    using enum base64_avx2::Alphabet;
    using enum base64_avx2::DecodePadding;

    std::uint8_t mode = 0;
    std::string_view payload;
    if (size != 0) {
        mode = data[0];
        payload = std::string_view(reinterpret_cast<const char*>(data + 1), size - 1);
    }

    const base64_avx2::Alphabet alphabet = (mode & 0x01u) != 0 ? UrlSafe : Standard;
    base64_avx2::DecodePadding padding = Required;
    if ((mode & 0x02u) != 0) padding = (mode & 0x04u) != 0 ? Optional : Omitted;
    const bool canonical = (mode & 0x08u) != 0;
    const bool padded = (mode & 0x10u) != 0;
    const bool request_small = (mode & 0x20u) != 0;

    const base64_avx2::DecodeOptions decode_options{alphabet, padding, canonical};
    const base64_avx2::EncodeOptions encode_options{alphabet, padded};
    check_decode(payload, decode_options, request_small);
    check_encode(payload, encode_options, request_small);
    return 0;
}
