# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

[English](README.md) | **简体中文**

`base64-avx2` 2.0 是面向 C++20 的高性能严格 Base64 编解码库，运行于 x86-64 AVX2。AVX2 在编译期强制要求，并由应用保证运行环境支持；库内没有运行时 CPU 检测，也没有标量回退。

## 环境要求

- x86-64 CPU 且支持 AVX2，操作系统或虚拟机已启用 YMM 状态；应用保证运行环境满足这一要求（库内没有运行时 CPU 检测，也没有标量回退）。CMake 与 xmake 会检测编译器对 AVX2 的支持，并将相应编译选项仅应用于库目标；手动编译需自行提供该选项。
- C++20 编译器：CMake 与 xmake 均支持 GCC、Clang、AppleClang、MSVC 与 MinGW；两个构建系统都会在配置阶段校验编译器的 AVX2 支持。
- CMake 3.20+ 或 xmake。

## 快速开始

### CMake

```cmake
include(FetchContent)
FetchContent_Declare(base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main)  # 生产环境请固定发布标签或 commit
FetchContent_MakeAvailable(base64_avx2)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

源码内置时改用 `add_subdirectory(third_party/base64-avx2)`。该目标自动传递头文件路径与 C++20 要求，并且只对库目标应用 AVX2 选项；作为子项目时测试默认关闭。

### 安装后引入

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBASE64_AVX2_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /desired/prefix
```

```cmake
find_package(base64_avx2 2.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

通过 `-DCMAKE_PREFIX_PATH=/desired/prefix` 指定安装位置。Windows + Visual Studio 下在构建与安装命令后加 `--config Release`，消费端配置时加 `-A x64`；需要共享库时使用 `-DBUILD_SHARED_LIBS=ON`。

### 手动编译与 xmake

库源码需要用 AVX2 编译；应用源码不需要 AVX2 选项。手动编译需自行传入 AVX2 选项，并由应用保证运行于支持 AVX2 的 CPU：

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

使用 xmake（GCC、Clang、AppleClang、MSVC 与 MinGW）：

```bash
xmake f -m release -y
xmake build
```

Windows 下，xmake 在 Visual Studio 环境中使用 MSVC，在 MSYS2 环境中使用 MinGW；若 MinGW 自动检测失败，可追加 `--toolchain=mingw --sdk=<msys2-root>/ucrt64`。

## 按场景使用

完整可运行示例：[`examples/use-cases`](examples/use-cases)、[`examples/cmake-consumer`](examples/cmake-consumer) 与 [`examples/fetchcontent-consumer`](examples/fetchcontent-consumer)。

### JWT 风格令牌（base64url，无填充）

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

`DecodePadding::Omitted` 拒绝任何 `=`；`canonical = true` 拒绝非零尾位。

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

默认解码器使用 Standard 字母表、要求带填充并校验 canonical 尾位。

### 二进制负载与调用者缓冲区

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

`encode_into` 与 `decode_into` 避免逐次调用分配，只写入返回长度内的字节；输入与输出不得重叠。目标缓冲区不足时会在写入前抛出 `OutputTooSmall`。

### 校验与错误处理

```cpp
const base64_avx2::DecodeOptions strict{};  // Standard、Required 填充、canonical
if (!base64_avx2::validate(untrusted, strict)) {
    // 不抛异常直接拒绝。
}

try {
    const std::string bytes = base64_avx2::decode(untrusted, strict);
} catch (const base64_avx2::Error& error) {
    // error.code(): ErrorCode；error.index(): 出错字节位置或 npos。
}
```

`validate()` 不抛异常且与 `decode()` 一致；`Error` 继承自 `std::invalid_argument`，携带精确错误码与字节位置。

### 编译期与运行时
同一组 API 可同时用于常量表达式与运行时：`encode()`、`decode()`、`encode_into()`、`decode_into()` 与 `validate()` 均为 `constexpr`，运行时调用 AVX2 库，编译期求值使用可移植标量路径与 C++20 constexpr 支持。字符串返回接口可直接用于常量表达式；若要在编译期保存结果，可使用不分配内存的固定缓冲区接口（运行时同样适用）：

```cpp
#include <array>
#include <utility>
#include <base64_avx2.hpp>

static_assert(base64_avx2::encode("hello").size() == 8);
static_assert(base64_avx2::decode("aGVsbG8=")[4] == 'o');
static_assert(base64_avx2::validate("aGVsbG8="));

constexpr auto kHello = [] {
    std::array<char, base64_avx2::decoded_size_max(8)> bytes{};
    const auto n = base64_avx2::decode_into(bytes, "aGVsbG8=");
    return std::pair{bytes, n};
}();
static_assert(kHello.second == 5 && kHello.first[0] == 'h');
```

## API 概览

所有函数位于命名空间 `base64_avx2`，无状态且线程安全；`base64_avx2::version` 为 `"2.0.0"`。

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

- `Required` 只接受带填充输入；`Optional` 同时接受带填充与无填充输入；`Omitted` 拒绝任何 `=`。
- 字母表不会自动识别；空白与非字母表字符会被拒绝。
- `canonical = true` 拒绝非零尾位；设为 `false` 可接受。
- `encoded_size` 是精确长度；`decoded_size_max` 是目标缓冲区的安全上界。

## 构建与测试

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

CTest 运行零外部依赖的测试套件，以及验证必须启用 AVX2 代码生成的编译门槛测试。CI 覆盖 Linux 上的 GCC 与 Clang、macOS x86-64 上的 AppleClang、Windows 上的 MSVC，以及分别使用 GCC、AppleClang 与 MSVC 的 xmake 构建。

### 性能

以下参考吞吐通过 [Compiler Explorer](https://godbolt.org/) 测得（Xeon Platinum 8488C、GCC 16.2、`-O3 -DNDEBUG -mavx2 -std=c++20`、Standard 字母表、6 轮共享执行实例运行累计的 best-of-30），缓冲区 API 单位为 MiB/s：

| 输入 | `encode_into` | `decode_into` |
|---|---:|---:|
| 64 B | 5233 | 3161 |
| 1 KiB | 16274 | 12653 |
| 64 KiB | 17723 | 15769 |
| 1 MiB | 14827 | 13716 |
| 8 MiB | 9791 | 12207 |

Compiler Explorer 是共享且异构的执行服务，这些数值仅供参考。

## 许可证

本项目采用 **MIT + No Capture License（MITNC-1.1）**，SPDX 标识为 `LicenseRef-MITNC-1.1`，见 [LICENSE](LICENSE)。这是源码可见（source-available）许可证，并非 OSI 认证的开源许可证；再分发时须保留许可证全文、版权声明与源码头。第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
