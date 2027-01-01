# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

**English** | [简体中文](README.zh-CN.md)

A strict, high-performance Base64 codec for C++20 on x86-64 AVX2. AVX2 is required at compile time and guaranteed by the application at runtime; there is no runtime CPU detection or scalar fallback.

## Requirements

- x86-64 CPU with AVX2 and YMM state enabled by the OS or VM; the application guarantees this at runtime (there is no runtime CPU detection or scalar fallback). CMake and xmake detect compiler support and pass the AVX2 flag to the library target; manual builds must supply the flag themselves.
- C++20 compiler: GCC, Clang, AppleClang, MSVC and MinGW are supported by both CMake and xmake; both build systems verify AVX2 compiler support at configure time.
- CMake 3.20+ or xmake.

## Quick start

### CMake

```cmake
include(FetchContent)
FetchContent_Declare(base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main)  # pin a release tag or commit in production
FetchContent_MakeAvailable(base64_avx2)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

For a vendored checkout, use `add_subdirectory(third_party/base64-avx2)` instead. The target carries the include path and C++20 requirement, and applies AVX2 flags only to the library target. Tests are off by default when consumed as a subproject.

### Installed package

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /desired/prefix
```

```cmake
find_package(base64_avx2 2.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

Point CMake at the prefix with `-DCMAKE_PREFIX_PATH=/desired/prefix`. On Windows with Visual Studio, add `--config Release` to the build and install commands and configure consumers with `-A x64`. Use `-DBUILD_SHARED_LIBS=ON` for a shared library.

### Manual and xmake

Compile the library sources with AVX2; application sources need no AVX2 flags. Manual builds are responsible for passing the AVX2 flag and running on an AVX2-capable CPU:

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

With xmake (GCC, Clang, AppleClang, MSVC and MinGW):

```bash
xmake f -m release -y
xmake build
```

On Windows, xmake uses MSVC in a Visual Studio environment or MinGW in an MSYS2 environment; add `--toolchain=mingw --sdk=<msys2-root>/ucrt64` if MinGW auto-detection fails.

## Usage by scenario

Full runnable examples: [`examples/use-cases`](examples/use-cases), [`examples/cmake-consumer`](examples/cmake-consumer), and [`examples/fetchcontent-consumer`](examples/fetchcontent-consumer).

### JWT-style tokens (base64url, unpadded)

```cpp
constexpr base64_avx2::DecodeOptions kTokenDecode{
    base64_avx2::Alphabet::UrlSafe,
    base64_avx2::DecodePadding::Omitted,
    true};

std::string encode_segment(std::string_view json) {
    return base64_avx2::encode(json, {base64_avx2::Alphabet::UrlSafe, false});
}

std::optional<std::string> decode_segment(std::string_view segment) {
    if (!base64_avx2::validate(segment, kTokenDecode)) return std::nullopt;
    return base64_avx2::decode(segment, kTokenDecode);
}
```

`DecodePadding::Omitted` rejects `=`, and `canonical = true` rejects non-zero trailing bits.

### HTTP Basic authentication

```cpp
std::string basic_auth(std::string_view user, std::string_view password) {
    std::string credentials;
    credentials.reserve(user.size() + 1 + password.size());
    credentials.append(user);
    credentials.push_back(':');
    credentials.append(password);
    return "Basic " + base64_avx2::encode(credentials);
}

std::optional<std::string> parse_basic_auth(std::string_view header) {
    constexpr std::string_view kPrefix = "Basic ";
    if (!header.starts_with(kPrefix)) return std::nullopt;
    const std::string_view encoded = header.substr(kPrefix.size());
    if (!base64_avx2::validate(encoded)) return std::nullopt;
    return base64_avx2::decode(encoded);
}
```

The default decoder uses the Standard alphabet, requires padding, and checks canonical trailing bits.

### Binary payloads with caller-owned buffers

```cpp
const std::string_view bytes(reinterpret_cast<const char*>(frame.data()), frame.size());
std::string encoded(base64_avx2::encoded_size(bytes.size()), '\0');
const std::size_t encoded_len = base64_avx2::encode_into(
    std::span<char>(encoded.data(), encoded.size()), bytes);
encoded.resize(encoded_len);

std::string decoded(base64_avx2::decoded_size_max(encoded.size()), '\0');
const std::size_t decoded_len = base64_avx2::decode_into(
    std::span<char>(decoded.data(), decoded.size()), encoded);
decoded.resize(decoded_len);
```

`encode_into` and `decode_into` avoid per-call allocation and write only the bytes they return. Input and output must not overlap; a destination that is too small throws `OutputTooSmall` before writing.

### Validation and error handling

```cpp
const base64_avx2::DecodeOptions strict{};  // Standard, Required padding, canonical
if (!base64_avx2::validate(untrusted, strict)) {
    // Reject without exceptions.
}

try {
    const std::string bytes = base64_avx2::decode(untrusted, strict);
} catch (const base64_avx2::Error& error) {
    // error.code(): ErrorCode; error.index(): offending byte offset, or npos.
}
```

`validate()` is noexcept and agrees with `decode()`. `Error` derives from `std::invalid_argument` and carries a precise code and byte offset.

## API overview

All functions live in namespace `base64_avx2`, are stateless and thread-safe. `version` is `"2.0.0"`; `version_major`, `version_minor`, and `version_patch` are inline constants, and the header defines no version macros.

```cpp
enum class Alphabet { Standard, UrlSafe };
enum class DecodePadding { Required, Optional, Omitted };

struct EncodeOptions { Alphabet alphabet = Alphabet::Standard; bool padded = true; };
struct DecodeOptions {
    Alphabet alphabet = Alphabet::Standard;
    DecodePadding padding = DecodePadding::Required;
    bool canonical = true;
};

std::string encode(std::string_view input, EncodeOptions options = {});
std::size_t encode_into(std::span<char> output, std::string_view input, EncodeOptions options = {});
std::string decode(std::string_view input, DecodeOptions options = {});
std::size_t decode_into(std::span<char> output, std::string_view input, DecodeOptions options = {});
bool validate(std::string_view input, DecodeOptions options = {}) noexcept;
constexpr std::size_t encoded_size(std::size_t input_size, bool padded = true) noexcept;
constexpr std::size_t decoded_size_max(std::size_t input_size) noexcept;
```

- `Required` accepts padded input only; `Optional` accepts padded and unpadded input; `Omitted` rejects any `=`.
- Alphabets are never auto-detected; whitespace and non-alphabet characters are rejected.
- `canonical = true` rejects non-zero trailing bits; set it to `false` to accept them.
- Unknown enum values are rejected defensively: an invalid `Alphabet` yields `ErrorCode::InvalidAlphabet` with `index() == npos` (or `false` from `validate()`), even for empty input; an invalid `DecodePadding` is reported as `InvalidLength` at `input.size()` for non-empty input and ignored for empty input.
- `encoded_size` is exact; `decoded_size_max` is a safe upper bound. Both saturate to `std::numeric_limits<std::size_t>::max()` if the mathematical result would overflow. `decoded_size_max` never exceeds `input_size`, so it cannot overflow; a saturated `encoded_size` must not be used as an allocation size.

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest runs the self-contained test suite, the AVX2 compile gate, and an exception-mode gate that checks the public header rejects mismatched compiler flags. CI covers GCC and Clang on Linux, AppleClang on macOS x86-64, MSVC on Windows, and xmake with GCC, AppleClang and MSVC; it also verifies shared-library builds and installed consumers on Linux, macOS and Windows, ASan + UBSan tests, a 20-second libFuzzer run, and no-exception builds (CMake GCC/MSVC and xmake).

### Exception modes

Exceptions are enabled by default. Disable them with `-DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF` (CMake) or `--exceptions=n` (xmake). The mode is part of the ABI contract: the library, every consumer, and every translation unit including the public header must agree. Mixing modes is undefined behavior. Both build systems publish the matching compile flag and `BASE64_AVX2_NO_EXCEPTIONS` definition to consumers, and the header rejects mismatched compiler settings with `#error`.

With exceptions disabled, `encode`, `encode_into`, `decode`, and `decode_into` call `std::abort()` on any error (invalid options, malformed input, or an output buffer that is too small) instead of throwing. `validate()` remains non-throwing and available. The full exception-based test suite is replaced by a small smoke test plus the header exception-mode gate.

For manual builds, pass `-fno-exceptions -DBASE64_AVX2_NO_EXCEPTIONS=1` (GCC/Clang) or `/EHs-c- /D_HAS_EXCEPTIONS=0 /DBASE64_AVX2_NO_EXCEPTIONS=1` (MSVC) consistently to the library and every consumer. With exceptions enabled (the default), consumers must compile with exceptions enabled; the header rejects disabled exceptions unless the library was built in no-exception mode.

```bash
cmake -S . -B build-noexcept -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF
xmake f -m release --exceptions=n -y
```

### Fuzzing

Building the fuzzer requires Clang with libFuzzer support, tests disabled, and exceptions enabled. The differential harness checks `validate`, `encode`, `decode`, and `decode_into` against the independent reference implementation, including error codes and positions; CI runs it for 20 seconds on every push.

```bash
cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBASE64_AVX2_BUILD_TESTS=OFF -DBASE64_AVX2_BUILD_FUZZERS=ON
cmake --build build-fuzz --target base64_avx2_fuzz_decode
./build-fuzz/base64_avx2_fuzz_decode -max_total_time=60
```

### Performance

Reference throughput via [Compiler Explorer](https://godbolt.org/) (Xeon Platinum 8488C, GCC 16.2, `-O3 -DNDEBUG -mavx2 -std=c++20`, Standard alphabet, best-of-30 across six shared-executor runs), buffer API in MiB/s:

| Input | `encode_into` | `decode_into` |
|---|---:|---:|
| 64 B | 5233 | 3161 |
| 1 KiB | 16274 | 12653 |
| 64 KiB | 17723 | 15769 |
| 1 MiB | 14827 | 13716 |
| 8 MiB | 9791 | 12207 |

Compiler Explorer is a shared, heterogeneous execution service; these numbers are indicative only.

## License

This project is licensed under the **MIT + No Capture License (MITNC-1.1)**, SPDX `LicenseRef-MITNC-1.1` — see [LICENSE](LICENSE). It is source-available, not OSI-approved open source; retain the license text, copyright notice and source headers when redistributing. Third-party attribution is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
