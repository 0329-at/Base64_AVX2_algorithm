# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

**English** | [简体中文](README.zh-CN.md)

`base64-avx2` 2.0 is a strict, high-performance Base64 codec for C++20, built for x86-64 AVX2 from the ground up. AVX2 is enforced at compile time and the application guarantees an AVX2-capable CPU and OS. There is **no runtime CPU detection and no scalar fallback**.

## Design positioning

| Dimension | Position |
|---|---|
| Semantics | Strict RFC 4648: Standard and URL-safe alphabets, padded or unpadded encoding, explicit decode padding policies, canonical trailing-bit validation, precise error codes and byte offsets. Whitespace and non-alphabet characters are rejected. |
| Performance | Compile-time AVX2-only codec. The encoder uses overlap loads, multiply/shift reshuffling, four-block unrolling and a 12-byte SIMD tail. The decoder fuses validation and 6-bit mapping with a hash lookup, unrolls 128-character blocks and uses exact-tail-safe stores. |
| API | Small stateless free-function API in namespace `base64_avx2`: string-returning and caller-buffer entry points, `validate()` without exceptions, zero runtime dependencies. |
| Target users | C++20 services and tools that need fast strict Base64 on AVX2 hosts and can guarantee the CPU/OS at deployment time. |
| Not intended for | Non-AVX2 CPUs (use another build or decode before calling), forgiving WHATWG/MIME decoding with whitespace, streaming, alphabet auto-detection, AVX-512 paths, C ABI, or OSI open-source licensing. |

## Requirements

| Item | Requirement |
|---|---|
| CPU / OS | x86-64 with AVX2 (Haswell 2013+ / Excavator 2015+) and YMM state enabled by the OS or VM. |
| Compiler | C++20. Locally verified with GCC 16.2; the CI matrix covers GCC (Linux), Clang (Linux), AppleClang (macOS x86-64) and MSVC (Windows). |
| Build | CMake 3.20+. A companion `xmake.lua` supports GCC, Clang and MinGW; MSVC users should use CMake. |
| Runtime | No runtime CPU check and no fallback. On a CPU without AVX2 the process faults with an illegal instruction. `-march=native` is not used and should not be added. |
| MSVC note | Microsoft documents that `/arch:AVX2` may also enable certain related non-vector instructions such as BMI. |

> **Why AVX2-only?** It removes runtime dispatch, fallback code and their maintenance/performance costs. This is a deliberate product requirement: only enable AVX2 when you know the execution target supports it.

## Integration

Every CMake method exposes the same target, `base64_avx2::base64_avx2`. It carries the include path and the C++20 requirement, and applies `-mavx2` (GCC/Clang) or `/arch:AVX2` (MSVC) only to the library target. Your own targets do not need AVX2 flags.

| Scenario | Recommended method |
|---|---|
| Source vendored in your repository, or offline builds | `add_subdirectory` (section 1) |
| CMake should download and build it automatically | `FetchContent` (section 2) |
| One prebuilt copy shared by several projects | Install + `find_package` (section 3) |
| No CMake (GCC / Clang / MinGW) | Manual compilation (section 4) or xmake (section 5) |

### 1. CMake add_subdirectory (vendored / offline)

Place this repository under `third_party/base64-avx2`, then add:

```cmake
add_subdirectory(third_party/base64-avx2)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

As a subproject, tests are OFF by default. No include directories or AVX2 flags are needed on `my_app`.

### 2. CMake FetchContent (automatic download)

```cmake
include(FetchContent)
FetchContent_Declare(
    base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main # pin a release tag or commit for reproducible builds
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(base64_avx2)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

Complete runnable example: [`examples/fetchcontent-consumer`](examples/fetchcontent-consumer). To use a local checkout offline instead, pass `-DFETCHCONTENT_SOURCE_DIR_BASE64_AVX2=/path/to/checkout`, or use `add_subdirectory`.

### 3. Installed package (find_package)

Build and install a lean library (tests disabled):

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBASE64_AVX2_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /desired/prefix
```

Omit `-G Ninja` if Ninja is not installed. On Windows with Visual Studio, configure with `-A x64` instead of `-G Ninja` and add `--config Release` to the build and install commands.

Consume the installed package:

```cmake
find_package(base64_avx2 2.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

Point CMake at the install prefix with `-DCMAKE_PREFIX_PATH=/desired/prefix` (or `-Dbase64_avx2_DIR=/desired/prefix/lib/cmake/base64_avx2`). A complete consumer is in [`examples/cmake-consumer`](examples/cmake-consumer). For a shared library, build with `-DBUILD_SHARED_LIBS=ON`; on Windows, make sure `base64_avx2.dll` is findable at runtime (for example, copy it next to the executable).

### 4. Manual compilation (GCC / Clang)

Compile the library separately with AVX2, then build your application without AVX2 flags:

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

This works with any GCC/Clang-compatible `c++` driver and archive tool. Only the library sources require AVX2 code generation; without `-mavx2`, compilation fails at a descriptive `#error`. The application translation unit includes only the public header and needs no AVX2 flag. MSVC users should use the CMake target, which applies `/arch:AVX2` only to the library.

### 5. xmake (GCC / Clang / MinGW)

```bash
xmake f -m release -y
xmake build
xmake test
```

On Windows, run these commands from an MSYS2 MinGW environment; if xmake cannot locate the toolchain automatically, add `--toolchain=mingw --sdk=<msys2-root>/ucrt64` to the configure command. The xmake script passes `-mavx2`; MSVC users should use CMake.

### CMake options when consumed as a subproject

| Option | Default | Purpose |
|---|---|---|
| `BASE64_AVX2_BUILD_TESTS` | `OFF` as a subproject (`ON` top-level) | Build the self-contained test executable. |
| `BUILD_SHARED_LIBS` | `OFF` | Build a shared library instead of a static one. |

## Tutorial

### 1. Encode and decode strings

```cpp
#include <base64_avx2.hpp>
#include <iostream>

int main() {
    const std::string encoded = base64_avx2::encode("hello, world!");
    std::cout << encoded << "\n";                // aGVsbG8sIHdvcmxkIQ==
    std::cout << base64_avx2::decode(encoded) << "\n"; // hello, world!
}
```

`encode` accepts any byte sequence (`std::string_view`). `decode` validates the input and throws `base64_avx2::Error` on malformed data.

### 2. URL-safe, unpadded (JWT style)

```cpp
const base64_avx2::EncodeOptions enc{base64_avx2::Alphabet::UrlSafe, false};
const base64_avx2::DecodeOptions dec{
    base64_avx2::Alphabet::UrlSafe, base64_avx2::DecodePadding::Omitted, true};

const std::string token = base64_avx2::encode(payload, enc);
const std::string restored = base64_avx2::decode(token, dec);
```

`DecodePadding::Omitted` rejects any `=`. Use `Optional` to accept padded and unpadded input, or `Required` (the default) for padded input only.

### 3. Encode or decode into a caller-owned buffer

```cpp
#include <span>

const std::string_view input = data;

std::string encoded(base64_avx2::encoded_size(input.size()), 0);
std::span<char> encoded_span(encoded.data(), encoded.size());
const std::size_t encoded_len = base64_avx2::encode_into(encoded_span, input);
encoded.resize(encoded_len);

std::string decoded(base64_avx2::decoded_size_max(encoded.size()), 0);
std::span<char> decoded_span(decoded.data(), decoded.size());
const std::size_t decoded_len = base64_avx2::decode_into(decoded_span, encoded);
decoded.resize(decoded_len);
```

The buffer API avoids per-call allocation. `decode_into` writes only the bytes it returns and leaves the rest of a larger span untouched. Input and output must not overlap. If the output is too small, the input is validated first and then `ErrorCode::OutputTooSmall` is thrown without touching the buffer.

### 4. Validate without exceptions and inspect errors

```cpp
const base64_avx2::DecodeOptions options{};  // Standard, Required padding, canonical

if (!base64_avx2::validate(input, options)) {
    // Reject, or call decode() inside try/catch for details.
}

try {
    const std::string bytes = base64_avx2::decode(input, options);
} catch (const base64_avx2::Error& e) {
    e.code();   // base64_avx2::ErrorCode
    e.index();  // offending byte offset, or base64_avx2::npos for OutputTooSmall
    e.what();   // human-readable message
}
```

`base64_avx2::Error` derives from `std::invalid_argument`; `ErrorCode::Ok` is never carried by an exception.

## API reference

All functions are in namespace `base64_avx2` and are thread-safe and stateless. `base64_avx2::version` is `"2.0.0"`.

```cpp
enum class Alphabet { Standard, UrlSafe };
enum class DecodePadding { Required, Optional, Omitted };

struct EncodeOptions { Alphabet alphabet = Alphabet::Standard; bool padded = true; };
struct DecodeOptions {
    Alphabet alphabet = Alphabet::Standard;
    DecodePadding padding = DecodePadding::Required;
    bool canonical = true;
};
```

| Function | Behavior |
|---|---|
| `std::string encode(std::string_view input, EncodeOptions = {})` | Encode arbitrary bytes; fails only on allocation failure. |
| `std::size_t encode_into(std::span<char> output, std::string_view input, EncodeOptions = {})` | Encode into `output`; returns characters written; throws `OutputTooSmall` before writing if capacity is insufficient. |
| `std::string decode(std::string_view input, DecodeOptions = {})` | Validate and decode; throws `base64_avx2::Error` on invalid input. |
| `std::size_t decode_into(std::span<char> output, std::string_view input, DecodeOptions = {})` | Validate and decode into `output`; returns bytes written. Input errors win over `OutputTooSmall`. |
| `bool validate(std::string_view input, DecodeOptions = {}) noexcept` | Non-throwing validity check; always agrees with `decode`. |
| `constexpr std::size_t encoded_size(std::size_t n, bool padded = true) noexcept` | Exact encoded length. |
| `constexpr std::size_t decoded_size_max(std::size_t n) noexcept` | Safe upper bound for a decoded buffer of `n` input characters. |

`Standard` uses `A-Z a-z 0-9 + /`; `UrlSafe` uses `A-Z a-z 0-9 - _`. The alphabets are never auto-detected.

### Padding policies

| Input form | `Required` | `Optional` | `Omitted` |
|---|---|---|---|
| Padded (`Zg==`, `Zm8=`, `Zm9v`) | Yes | Yes | No |
| Unpadded (`Zg`, `Zm8`) | No | Yes | Yes |
| Malformed length (`Zg=`) or misplaced `=` | No | No | No |

### Canonical trailing bits and errors

With `canonical = true` (default), unused low bits in the final partial quantum must be zero: `AB==` and `AAB=` are rejected with `NonCanonical` at the final payload character. Set `canonical = false` to accept non-zero trailing bits.

| `ErrorCode` | Meaning | `index()` |
|---|---|---|
| `InvalidLength` | Length is invalid for the selected padding policy (also used defensively for out-of-range `DecodePadding` values). | `input.size()` |
| `InvalidCharacter` | Byte is not in the selected alphabet and is not `=`. | Offending offset |
| `InvalidPadding` | `=` is misplaced or more than two trailing `=` occur. | Offending offset |
| `NonCanonical` | Unused low bits in the partial final quantum are non-zero. | Final payload offset |
| `OutputTooSmall` | Buffer destination is too small. | `base64_avx2::npos` |

Precedence: structural length/padding-run checks, then the first invalid payload byte, then canonical trailing bits, then output capacity (for `decode_into`). Empty input is valid and produces zero bytes. Option enums must hold defined values; out-of-range `Alphabet` casts are outside the contract.

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

- The self-contained suite has **95 tests, 5,133,482 checks** and typically finishes in under 10 seconds. It covers RFC 4648 vectors, every byte value, exhaustive lengths and block boundaries, both alphabets, all padding policies, canonical handling, error codes/indices/precedence, buffer sentinel guards, independent Python-generated vectors, large-input SHA-256 digests, front-and-tail OS guard pages, differential fuzzing and mutation tests.
- CTest runs two tests: the suite above and a compile gate that invokes the configured compiler without AVX2 flags and requires the descriptive failure. CI (`.github/workflows/ci.yml`) covers GCC and Clang on Linux, AppleClang on macOS x86-64, MSVC on Windows and GCC with xmake on Linux; the Linux GCC job also verifies installed-package and FetchContent consumption.
- Reference measurements via the [Compiler Explorer](https://godbolt.org/) execution service (Intel Xeon Platinum 8488C, 2 vCPU shared sandbox, GCC 16.2, `-O3 -DNDEBUG -mavx2 -std=c++20`, Standard alphabet, best-of-30 across six independent runs of five samples), buffer API throughput was:

| Input | `encode_into` | `decode_into` |
|---|---:|---:|
| 64 B | 5233 MiB/s | 3161 MiB/s |
| 1 KiB | 16274 MiB/s | 12653 MiB/s |
| 64 KiB | 17723 MiB/s | 15769 MiB/s |
| 1 MiB | 14827 MiB/s | 13716 MiB/s |
| 8 MiB | 9791 MiB/s | 12207 MiB/s |

The median of the six per-run medians is lower in several cells because shared executors are noisy; the table keeps the earlier best-of-30 convention. Compiler Explorer is a shared, heterogeneous execution service (executor hosts vary between Xeon and EPYC models); throughput depends on CPU, compiler, input size and system load, and these values are indicative only.

## Implementation and safety

- Public header: [`include/base64_avx2.hpp`](include/base64_avx2.hpp). Sources: `src/codec.cpp` (API, errors, capacity), `src/kernel.hpp` (AVX2 gate, padding planner, scalar tail), `src/avx2.cpp` (encoder and decoder kernels).
- Encoder: 24 bytes to 32 characters per block; overlap-load reshuffle with masks, `vpmulhuw` and `vpmullw`; four-block unrolling; 12-byte SIMD tail; scalar handling for the final 0–11 bytes and padding.
- Decoder: fused hash-LUT validation/translation, 128-character unrolled loop, `vpmaddubsw`/`vpmaddwd` packing without `vpermd`, exact-tail-safe stores, 16-character SIMD tail, and a shared scalar tail for exact error locations.
- No load or store goes outside the caller input/output bounds. Overlapping stores are used only when later real output bytes overwrite the overlap; the final store writes exactly 24 or 12 bytes. `validate`, `decode` and `decode_into` run the same kernel, so validity always agrees.
- The public header defines the API and documented behavior; the test suite exercises RFC 4648 vectors, padding policies, error precedence and buffer-boundary guarantees.

## License

This project is licensed under the **MIT + No Capture License (MITNC-1.1)**, SPDX identifier `LicenseRef-MITNC-1.1` — see [`LICENSE`](LICENSE). It is a **source-available** license, not OSI-approved open source. Commercial use, modification and redistribution are permitted for parties that are not Excluded Parties under the license terms; keep the license text, copyright notice and SPDX/Rights-Reserved headers with copies. Algorithm/table material adapted from aklomp/base64 (BSD-2-Clause) and simdutf (MIT) remains under its original license; see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).