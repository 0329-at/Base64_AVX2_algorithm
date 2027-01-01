# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

**English** | [简体中文](README.zh-CN.md)

A strict, high-performance Base64 codec for C++20 on x86-64 AVX2, with exception and no-exception build modes.

## Requirements

- C++20 compiler: GCC, Clang, AppleClang, MSVC, or MinGW.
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

For a vendored checkout use `add_subdirectory(third_party/base64-avx2)`; tests are off by default in that case.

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

Pass `-DCMAKE_PREFIX_PATH=/desired/prefix`; with Visual Studio add `--config Release` to build/install and `-A x64` when configuring consumers. Use `-DBUILD_SHARED_LIBS=ON` for a shared library.

### Manual and xmake

Only the library sources need AVX2; application sources do not.

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

```bash
xmake f -m release -y
xmake build
```

On Windows, xmake uses MSVC in a Visual Studio environment or MinGW in an MSYS2 environment; add `--toolchain=mingw --sdk=<msys2-root>/ucrt64` if MinGW is not detected automatically.

## Usage

Runnable examples: [`examples/use-cases`](examples/use-cases), [`examples/cmake-consumer`](examples/cmake-consumer), and [`examples/fetchcontent-consumer`](examples/fetchcontent-consumer).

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

### Binary data with caller-owned buffers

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

`encode_into` and `decode_into` avoid per-call allocation and write only the bytes they return. Input and output buffers must not overlap; `encode_into` rejects a too-small destination before writing.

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

- `DecodePadding` controls `=` handling: `Required` accepts padded input only, `Optional` accepts both padded and unpadded input, and `Omitted` accepts unpadded input only. With `canonical = true`, unused bits at the end must be zero.
- Alphabets are never auto-detected; whitespace and any character outside the alphabet are rejected.
- `encoded_size` and `decoded_size_max` report output sizes. `encode_into` and `decode_into` write directly into caller-provided buffers, which must not overlap the input; `encode_into` rejects a too-small buffer before writing.

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest runs the self-contained test suite, covering differential tests, guard pages, SIMD positions, padding/canonical combinations, precomputed vectors, size queries, and static contracts. Two compile gates verify that building without AVX2 fails and that mixed exception modes are rejected. CI also exercises shared-library builds and installed consumers, ASan + UBSan, libFuzzer, and no-exception builds.

### Exception modes

Exceptions are enabled by default. Disable them with `-DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF` (CMake) or `--exceptions=n` (xmake). The mode is part of the ABI contract: the library, every consumer, and every translation unit including the public header must use the same mode; **mixing modes is undefined behavior**. The build systems propagate the matching compiler flag and `BASE64_AVX2_NO_EXCEPTIONS` definition to consumers, and the header rejects mismatched settings with `#error`.

With exceptions disabled, `encode`, `encode_into`, `decode`, and `decode_into` call `std::abort()` on any error instead of throwing; `validate()` stays `noexcept` and available. The full test suite is replaced by a smoke test and the header mode gate. For manual builds, pass `-fno-exceptions -DBASE64_AVX2_NO_EXCEPTIONS=1` (GCC/Clang) or `/EHs-c- /D_HAS_EXCEPTIONS=0 /DBASE64_AVX2_NO_EXCEPTIONS=1` (MSVC) consistently to the library and every consumer.

```bash
cmake -S . -B build-noexcept -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF
xmake f -m release --exceptions=n -y
```

### Fuzzing

Requires Clang with libFuzzer support, tests disabled, and exceptions enabled. The fuzz harness compares `validate`, `encode`, `decode`, and `decode_into` with the independent reference implementation, including error codes and error positions. CI runs it for 20 seconds on every push.

```bash
cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBASE64_AVX2_BUILD_TESTS=OFF -DBASE64_AVX2_BUILD_FUZZERS=ON
cmake --build build-fuzz --target base64_avx2_fuzz_decode
./build-fuzz/base64_avx2_fuzz_decode -max_total_time=60
```

## Performance

Reference throughput on Compiler Explorer (Xeon Platinum 8488C, Linux GCC 16.2, `-O3 -DNDEBUG -std=c++20 -mavx2`, Standard alphabet, Google Benchmark, median of 3 repetitions), in MiB/s. Encode throughput is measured in input bytes per second; decode throughput in decoded output bytes per second. Compiler Explorer hosts have heterogeneous hardware, and short-input performance is also sensitive to compiler code generation and call overhead; benchmark your own toolchain and workload locally.

| Input | encode | decode |
|---|---:|---:|
| 64 B | 7503.2 | 4622.3 |
| 1 KiB | 19820.7 | 15578.2 |
| 64 KiB | 22345.4 | 17228.3 |
| 1 MiB | 16633.3 | 15361.8 |
| 8 MiB | 12352.9 | 12743.9 |

## License

This project is licensed under the **MIT + No Capture License (MITNC-1.1)**, SPDX `LicenseRef-MITNC-1.1` — see [LICENSE](LICENSE). It is source-available, not OSI-approved open source; retain the license text, copyright notice and source headers when redistributing. Third-party attribution is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
