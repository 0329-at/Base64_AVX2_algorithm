# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

[English](README.md) | **简体中文**

`base64-avx2` 2.0 是面向 C++20 的 Base64 编解码库，专为 x86-64 AVX2 打造，兼顾高性能与严格校验。AVX2 是编译期硬性要求，运行环境由使用方保证；库本身不做运行时 CPU 探测，也没有 scalar fallback。

## 环境要求

- x86-64 CPU，支持 AVX2，且操作系统或虚拟机已开启 YMM 状态；运行环境由使用方保证。CMake 和 xmake 会在 configure 阶段检查编译器是否支持 AVX2，并只给库 target 添加对应编译选项；手动编译时需要自己传入该选项。
- C++20 编译器：CMake 和 xmake 均支持 GCC、Clang、AppleClang、MSVC 与 MinGW，并会检查编译器是否支持 AVX2。
- CMake 3.20+ 或 xmake。

## 快速开始

### CMake

```cmake
include(FetchContent)
FetchContent_Declare(base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main)  # 生产环境请改用固定的 release tag 或 commit
FetchContent_MakeAvailable(base64_avx2)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

如果源码已经在本地，也可以改用 `add_subdirectory(third_party/base64-avx2)`。这个 target 会自动带上头文件目录和 C++20 要求，并且只给库本身加 AVX2 选项；作为子项目引入时默认不构建测试。

### 安装后通过 find_package 引入

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /desired/prefix
```

```cmake
find_package(base64_avx2 2.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

用 `-DCMAKE_PREFIX_PATH=/desired/prefix` 指定安装位置。Windows 下使用 Visual Studio 生成器时，构建和安装命令要加 `--config Release`，使用方 configure 时加 `-A x64`；需要动态库时打开 `-DBUILD_SHARED_LIBS=ON`。

### 手动编译与 xmake

只有库源码需要 AVX2 选项，应用代码不需要。手动编译时请自行传入 AVX2 选项，并确保程序运行在支持 AVX2 的 CPU 上：

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

使用 xmake（支持 GCC、Clang、AppleClang、MSVC 与 MinGW）：

```bash
xmake f -m release -y
xmake build
```

Windows 上，xmake 会在 Visual Studio 环境中使用 MSVC，在 MSYS2 环境中使用 MinGW；如果 MinGW 没有被自动识别，可以加上 `--toolchain=mingw --sdk=<msys2-root>/ucrt64`。

## 典型使用场景

完整可运行示例：[`examples/use-cases`](examples/use-cases)、[`examples/cmake-consumer`](examples/cmake-consumer) 和 [`examples/fetchcontent-consumer`](examples/fetchcontent-consumer)。

### JWT 风格的 Token（base64url、无 padding）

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

`DecodePadding::Omitted` 不会接受任何 `=`；`canonical = true` 会拒绝末尾非零的 trailing bits。

### HTTP Basic 认证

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

默认解码配置使用 Standard 字母表、要求带 padding，并校验 canonical trailing bits。

### 二进制负载：直接写入调用方提供的 buffer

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

`encode_into` 和 `decode_into` 不会在每次调用时重新分配内存，只写入实际返回的字节数。输入和输出不能重叠；目标 buffer 不够大时，会在写入前抛出 `OutputTooSmall`。

### 校验与错误处理

```cpp
const base64_avx2::DecodeOptions strict{};  // Standard、Required padding、canonical
if (!base64_avx2::validate(untrusted, strict)) {
    // 不抛异常，直接拒绝。
}

try {
    const std::string bytes = base64_avx2::decode(untrusted, strict);
} catch (const base64_avx2::Error& error) {
    // error.code() 是 ErrorCode；error.index() 是出错字节的位置，或 npos。
}
```

`validate()` 是 `noexcept`，结论与 `decode()` 保持一致。`Error` 继承自 `std::invalid_argument`，带有精确的错误码和出错字节位置。

## API 概览

所有函数都在命名空间 `base64_avx2` 下，无状态且线程安全。`version` 为 `"2.0.0"`；`version_major`、`version_minor`、`version_patch` 都是 inline 常量，头文件不再定义版本宏。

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

- `Required` 只接受带 padding 的输入；`Optional` 两种形式都接受；`Omitted` 不接受任何 `=`。
- 不会自动识别字母表；空白字符和字母表之外的字符一律拒绝。
- `canonical = true` 时会拒绝非零的 trailing bits，设为 `false` 则接受。
- 越界的枚举值会被防御性拒绝：非法 `Alphabet` 返回 `ErrorCode::InvalidAlphabet`，`index()` 为 `npos`（`validate()` 返回 `false`），即使输入为空也一样；非法 `DecodePadding` 在非空输入上按 `InvalidLength` 报告、位置为 `input.size()`，空输入则保持原有行为。
- `encoded_size` 返回精确长度，`decoded_size_max` 返回安全上界。若数学结果溢出，两者都会饱和到 `std::numeric_limits<std::size_t>::max()`。`decoded_size_max` 不会超过 `input_size`，因此实际不可能溢出；饱和后的 `encoded_size` 不能再拿来分配内存。

## 构建与测试

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest 会运行自包含测试套件、AVX2 compile gate，以及一个检查公共头文件能否拒绝异常模式不一致编译设置的 exception-mode gate。CI 覆盖 Linux（GCC、Clang）、macOS x86-64（AppleClang）、Windows（MSVC），以及 xmake 侧的 GCC、AppleClang 和 MSVC；此外还验证 Linux、macOS、Windows 上的动态库构建与安装后消费、ASan + UBSan 测试、20 秒的 libFuzzer 运行，以及禁用异常构建（CMake GCC/MSVC 与 xmake）。

### 异常模式

异常默认启用。CMake 用 `-DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF` 关闭，xmake 用 `--exceptions=n` 关闭。异常模式属于 ABI 约定的一部分：库、所有使用方，以及每个包含公共头文件的 translation unit 必须保持一致；混用模式属于未定义行为。两个构建系统都会把对应的编译选项和 `BASE64_AVX2_NO_EXCEPTIONS` 定义传递给使用方，头文件也会在检测到编译器设置不一致时用 `#error` 直接报错。

禁用异常后，`encode`、`encode_into`、`decode` 和 `decode_into` 在遇到任何错误时（非法选项、输入格式错误或输出 buffer 过小）会直接调用 `std::abort()`，不再抛异常；`validate()` 仍可正常使用，且不会抛异常。此时不再构建依赖异常的完整测试套件，改为运行一个精简的 smoke test 和头文件异常模式检查。

手动编译时，库和所有使用方都要一致地传入 `-fno-exceptions -DBASE64_AVX2_NO_EXCEPTIONS=1`（GCC/Clang），或 `/EHs-c- /D_HAS_EXCEPTIONS=0 /DBASE64_AVX2_NO_EXCEPTIONS=1`（MSVC）。默认启用异常时，使用方也必须启用异常；如果库是按禁用异常构建的，头文件才会接受禁用异常的编译设置。

```bash
cmake -S . -B build-noexcept -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF
xmake f -m release --exceptions=n -y
```

### Fuzz 测试

构建 fuzzer 需要支持 libFuzzer 的 Clang，同时关闭测试并保持异常启用。差分 harness 会把 `validate`、`encode`、`decode`、`decode_into` 的结果与独立参考实现对比，包括错误码和出错位置；CI 每次推送会运行 20 秒。

```bash
cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBASE64_AVX2_BUILD_TESTS=OFF -DBASE64_AVX2_BUILD_FUZZERS=ON
cmake --build build-fuzz --target base64_avx2_fuzz_decode
./build-fuzz/base64_avx2_fuzz_decode -max_total_time=60
```

### 性能

下面是在 [Compiler Explorer](https://godbolt.org/) 上测得的 buffer API 吞吐量（Xeon Platinum 8488C、GCC 16.2、`-O3 -DNDEBUG -mavx2 -std=c++20`、Standard 字母表；在共享执行节点上跑 6 轮，共 30 次采样取最好成绩，即 best-of-30），单位 MiB/s：

| 输入 | `encode_into` | `decode_into` |
|---|---:|---:|
| 64 B | 5233 | 3161 |
| 1 KiB | 16274 | 12653 |
| 64 KiB | 17723 | 15769 |
| 1 MiB | 14827 | 13716 |
| 8 MiB | 9791 | 12207 |

Compiler Explorer 的执行节点是共享且异构的，这些数字仅供参考。

## 许可证

本项目采用 **MIT + No Capture License（MITNC-1.1）**，SPDX 标识为 `LicenseRef-MITNC-1.1`，详见 [LICENSE](LICENSE)。这是 source-available 许可证，并非 OSI 认可的开源许可证；再分发时请保留许可证全文、版权声明和源文件中的许可证头。第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
