# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

[English](README.md) | **简体中文**

`base64-avx2` 是面向 C++20 的 x86-64 AVX2 Base64 编解码库，兼顾高性能与严格校验，支持启用或禁用异常两种构建模式。

## 环境要求

- 支持 C++20 的编译器：GCC、Clang、AppleClang、MSVC 或 MinGW。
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

如果源码已在本地，也可以改用 `add_subdirectory(third_party/base64-avx2)`；作为子项目引入时默认不构建测试。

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

用 `-DCMAKE_PREFIX_PATH=/desired/prefix` 指定安装位置；Windows 下使用 Visual Studio 生成器时，构建和安装加 `--config Release`，使用方 configure 时加 `-A x64`。需要动态库时打开 `-DBUILD_SHARED_LIBS=ON`。

### 手动编译与 xmake

只有库源码需要 AVX2，应用代码不需要。

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

```bash
xmake f -m release -y
xmake build
```

Windows 上，xmake 会在 Visual Studio 环境中使用 MSVC，在 MSYS2 环境中使用 MinGW；如果 MinGW 没有被自动识别，可以加上 `--toolchain=mingw --sdk=<msys2-root>/ucrt64`。

## 使用示例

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

`DecodePadding::Omitted` 不接受任何 `=`；`canonical = true` 会拒绝非零的 trailing bits。

### 二进制数据：写入调用方提供的缓冲区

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

`encode_into` 和 `decode_into` 不会在每次调用时重新分配内存，只写入实际返回的字节数。输入和输出 buffer 不能重叠；目标 buffer 不够大时，`encode_into` 会在写入前拒绝。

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

`validate()` 是 `noexcept`，结论与 `decode()` 一致。`Error` 继承自 `std::invalid_argument`，带有精确的错误码和出错字节位置。

## API 概览

所有函数都在命名空间 `base64_avx2` 下，无状态且线程安全。`version` 为 `"2.0.0"`；`version_major`、`version_minor`、`version_patch` 是 inline 常量，头文件不再定义版本宏。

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

- `DecodePadding` 控制 `=` 的处理方式：`Required` 只接受带 padding，`Optional` 两者都接受，`Omitted` 只接受不带 padding。`canonical = true` 时会校验末尾未使用的 bit 必须为 0。
- 不会自动识别字母表；空白字符和其他字母表之外的字符一律拒绝。
- `encoded_size` 和 `decoded_size_max` 用于查询输出大小。`encode_into` 和 `decode_into` 直接写入调用方提供的 buffer，要求输入和输出不重叠；buffer 不足时 `encode_into` 会在写入前报错。

## 构建与测试

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest 会运行自包含测试套件，覆盖差分测试、guard page、SIMD 位置、padding/canonical 组合、预计算向量、尺寸查询和静态契约。另外还有两项编译检查，分别确认未启用 AVX2、以及异常模式不一致时都会编译失败。CI 还会测试共享库构建、安装后的使用方示例、ASan + UBSan、libFuzzer 和无异常构建。

### 异常模式

异常默认启用。CMake 用 `-DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF` 关闭，xmake 用 `--exceptions=n` 关闭。异常模式属于 ABI 约定：库、所有使用方以及每个包含公共头文件的编译单元必须采用相同模式，**混用属于未定义行为**。构建系统会把相应的编译选项和 `BASE64_AVX2_NO_EXCEPTIONS` 宏一并传给使用方，公共头文件也会在编译期用 `#error` 拦截不一致的设置。

禁用异常后，`encode`、`encode_into`、`decode`、`decode_into` 遇到任何错误都会直接调用 `std::abort()`，不再抛异常；`validate()` 仍可正常使用并保持 `noexcept`。此时完整测试套件会换成一个简短的 smoke test 和头文件模式检查。手动编译时，库和所有使用方需要一致地传入 `-fno-exceptions -DBASE64_AVX2_NO_EXCEPTIONS=1`（GCC/Clang），或 `/EHs-c- /D_HAS_EXCEPTIONS=0 /DBASE64_AVX2_NO_EXCEPTIONS=1`（MSVC）。

```bash
cmake -S . -B build-noexcept -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_ENABLE_EXCEPTIONS=OFF
xmake f -m release --exceptions=n -y
```

### Fuzzing

需要支持 libFuzzer 的 Clang，编译时关闭测试并保持异常启用。这个 fuzz harness 会把 `validate`、`encode`、`decode`、`decode_into` 的结果与独立参考实现逐一比对，错误码和出错位置也包含在内；CI 每次运行 20 秒。

```bash
cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBASE64_AVX2_BUILD_TESTS=OFF -DBASE64_AVX2_BUILD_FUZZERS=ON
cmake --build build-fuzz --target base64_avx2_fuzz_decode
./build-fuzz/base64_avx2_fuzz_decode -max_total_time=60
```

## 性能

以下参考吞吐量来自 Compiler Explorer（Xeon Platinum 8488C、Linux GCC 16.2、`-O3 -DNDEBUG -std=c++20 -mavx2`、Standard 字母表、Google Benchmark，取 3 次重复的中位数），单位为 MiB/s。编码吞吐按输入字节数计算，解码吞吐按解码输出字节数计算。Compiler Explorer 的执行节点硬件并不统一，短输入性能也容易受到编译器生成代码和调用开销的影响，建议在本地针对自己的工具链和工作负载实测。

| 输入 | encode | decode |
|---|---:|---:|
| 64 B | 7503.2 | 4622.3 |
| 1 KiB | 19820.7 | 15578.2 |
| 64 KiB | 22345.4 | 17228.3 |
| 1 MiB | 16633.3 | 15361.8 |
| 8 MiB | 12352.9 | 12743.9 |

## 许可证

本项目采用 **MIT + No Capture License（MITNC-1.1）**，SPDX 标识为 `LicenseRef-MITNC-1.1`，详见 [LICENSE](LICENSE)。这是 source-available 许可证，并非 OSI 认可的开源许可证；再分发时请保留许可证全文、版权声明和源文件中的许可证头。第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
