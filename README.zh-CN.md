# base64-avx2

[![CI](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml/badge.svg)](https://github.com/0329-at/Base64_AVX2_algorithm/actions/workflows/ci.yml)
[![License: MITNC-1.1](https://img.shields.io/badge/License-MITNC--1.1-red.svg)](https://github.com/the-shop/mitnc/blob/v1.1/LICENSE)

[English](README.md) | **简体中文**

`base64-avx2` 2.0 是一个面向 C++20 的严格、高性能 Base64 编解码库，从设计起就以 x86-64 AVX2 为目标：AVX2 在编译期强制要求，运行环境由应用方保证具备 AVX2。库内**没有运行时 CPU 检测，也没有标量回退**。

## 设计定位

| 维度 | 定位 |
|---|---|
| 语义 | 严格 RFC 4648：Standard 与 URL-safe 字母表、带填充或不带填充编码、显式解码填充策略、canonical 尾位校验、精确错误码与字节位置；拒绝空白及非字母表字符。 |
| 性能 | 编译期 AVX2-only 编解码器。编码采用重叠加载、乘法/移位 reshuffle、四块展开与 12 字节 SIMD 尾；解码用 hash 查找融合校验与 6-bit 映射、128 字符展开与精确尾存储。 |
| API | 命名空间 `base64_avx2` 下的无状态自由函数：字符串返回与调用者缓冲区两种入口、无异常 `validate()`、零运行时依赖。 |
| 目标用户 | 需要严格 Base64 高速处理、并能在部署时保证 AVX2 宿主机的 C++20 服务与工具。 |
| 不适用于 | 非 AVX2 CPU（需换库或在调用前分发）、WHATWG/MIME 宽容空白解码、流式 API、字母表自动识别、AVX-512 路径、C ABI、OSI 开源许可场景。 |

## 环境要求

| 项目 | 要求 |
|---|---|
| CPU / OS | x86-64 且支持 AVX2（Haswell 2013+ / Excavator 2015+），操作系统或虚拟机已启用 YMM 状态。 |
| 编译器 | C++20。本地以 GCC 16.2 验证；CI 矩阵覆盖 GCC（Linux）、Clang（Linux）、AppleClang（macOS x86-64）与 MSVC（Windows）。 |
| 构建 | CMake 3.20+；附带的 `xmake.lua` 支持 GCC/Clang/MinGW，MSVC 请使用 CMake。 |
| 运行时 | 无运行时 CPU 检测与回退；在不支持 AVX2 的 CPU 上会触发非法指令。不使用也不应添加 `-march=native`。 |
| MSVC 说明 | Microsoft 文档指出 `/arch:AVX2` 可能同时启用某些相关非向量指令（如 BMI）。 |

> **为什么只支持 AVX2？** 这样可以去掉运行时分发、回退路径及其维护和性能成本。这是有意的产品约束：只有确认部署目标支持 AVX2 时才应启用本库。

## 引入方式

所有 CMake 引入方式都暴露同一个目标 `base64_avx2::base64_avx2`：它自动传递头文件路径与 C++20 要求，并且只对库目标应用 `-mavx2`（GCC/Clang）或 `/arch:AVX2`（MSVC）。你自己的目标不需要 AVX2 编译选项。

| 使用场景 | 推荐方式 |
|---|---|
| 源码内置在仓库中，或需要离线构建 | `add_subdirectory`（见下文 1） |
| 希望 CMake 自动下载并构建 | `FetchContent`（见下文 2） |
| 多个项目共享一份预构建安装 | 安装后 `find_package`（见下文 3） |
| 不使用 CMake（GCC / Clang / MinGW） | 手动编译（见下文 4）或 xmake（见下文 5） |

### 1. CMake add_subdirectory（源码内置 / 离线）

将本仓库放到 `third_party/base64-avx2`，然后添加：

```cmake
add_subdirectory(third_party/base64-avx2)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

作为子项目时测试默认关闭；`my_app` 无需重复添加头文件目录或 AVX2 编译选项。

### 2. CMake FetchContent（自动拉取）

```cmake
include(FetchContent)
FetchContent_Declare(
    base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main # 生产环境请固定发布标签或 commit
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(base64_avx2)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

完整可运行示例：[`examples/fetchcontent-consumer`](examples/fetchcontent-consumer)。如需离线使用本地源码，可传 `-DFETCHCONTENT_SOURCE_DIR_BASE64_AVX2=/path/to/checkout`，或直接使用 `add_subdirectory`。

### 3. 安装后通过 find_package 引入

构建并安装精简库（关闭测试）：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBASE64_AVX2_BUILD_TESTS=OFF
cmake --build build
cmake --install build --prefix /desired/prefix
```

未安装 Ninja 时可省略 `-G Ninja`。Windows + Visual Studio 下将 `-G Ninja` 换成 `-A x64`，并在构建与安装命令后加 `--config Release`。

在消费项目中引入安装包：

```cmake
find_package(base64_avx2 2.0 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE base64_avx2::base64_avx2)
```

通过 `-DCMAKE_PREFIX_PATH=/desired/prefix`（或 `-Dbase64_avx2_DIR=/desired/prefix/lib/cmake/base64_avx2`）指定安装位置。完整示例见 [`examples/cmake-consumer`](examples/cmake-consumer)。如需共享库，构建时加 `-DBUILD_SHARED_LIBS=ON`；Windows 下运行时需能定位 `base64_avx2.dll`（例如复制到可执行文件旁）。

### 4. 手动编译（GCC / Clang）

先单独以 AVX2 编译库，再以普通选项编译应用：

```bash
c++ -std=c++20 -O2 -mavx2 -I include -c src/codec.cpp src/avx2.cpp
ar rcs libbase64_avx2.a codec.o avx2.o
c++ -std=c++20 -O2 -I include app.cpp libbase64_avx2.a -o app
```

上述命令适用于任何兼容 GCC/Clang 选项的 `c++` 驱动与归档工具。只有库源码需要 AVX2 代码生成；缺少 `-mavx2` 时会触发清晰的 `#error`。应用翻译单元只包含公共头文件，无需 AVX2 选项。MSVC 用户请使用 CMake 目标（仅对库应用 `/arch:AVX2`）。

### 5. xmake（GCC / Clang / MinGW）

```bash
xmake f -m release -y
xmake build
xmake test
```

Windows 下请在 MSYS2 MinGW 环境中运行上述命令；若 xmake 无法自动定位工具链，可在配置命令中追加 `--toolchain=mingw --sdk=<msys2-root>/ucrt64`。xmake 脚本传递 `-mavx2`；MSVC 请使用 CMake。

### 作为子项目时的 CMake 选项

| 选项 | 默认值 | 用途 |
|---|---|---|
| `BASE64_AVX2_BUILD_TESTS` | 子项目 `OFF`（顶层 `ON`） | 构建零依赖测试程序。 |
| `BUILD_SHARED_LIBS` | `OFF` | 构建共享库而非静态库。 |

## 使用教程

### 1. 字符串编码与解码

```cpp
#include <base64_avx2.hpp>
#include <iostream>

int main() {
    const std::string encoded = base64_avx2::encode("hello, world!");
    std::cout << encoded << "\n";                // aGVsbG8sIHdvcmxkIQ==
    std::cout << base64_avx2::decode(encoded) << "\n"; // hello, world!
}
```

`encode` 接受任意字节序列（`std::string_view`）；`decode` 会校验输入，非法时抛出 `base64_avx2::Error`。

### 2. URL-safe 无填充（JWT 风格）

```cpp
const base64_avx2::EncodeOptions enc{base64_avx2::Alphabet::UrlSafe, false};
const base64_avx2::DecodeOptions dec{
    base64_avx2::Alphabet::UrlSafe, base64_avx2::DecodePadding::Omitted, true};

const std::string token = base64_avx2::encode(payload, enc);
const std::string restored = base64_avx2::decode(token, dec);
```

`DecodePadding::Omitted` 拒绝任何 `=`；`Optional` 同时接受带填充与无填充输入；默认的 `Required` 只接受带填充输入。

### 3. 写入调用者提供的缓冲区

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

缓冲区 API 避免每次调用分配内存。`decode_into` 只写入其返回长度内的字节，较大输出 span 的尾部保持不变；输入与输出不得重叠。输出容量不足时先校验输入，再抛出 `ErrorCode::OutputTooSmall`，且不改写输出缓冲区。

### 4. 无异常校验与错误读取

```cpp
const base64_avx2::DecodeOptions options{};  // Standard、Required 填充、canonical

if (!base64_avx2::validate(input, options)) {
    // 可直接拒绝，或在 try/catch 中调用 decode() 获取细节。
}

try {
    const std::string bytes = base64_avx2::decode(input, options);
} catch (const base64_avx2::Error& e) {
    e.code();   // base64_avx2::ErrorCode
    e.index();  // 出错字节位置；OutputTooSmall 为 base64_avx2::npos
    e.what();   // 人类可读消息
}
```

`base64_avx2::Error` 继承自 `std::invalid_argument`；异常中永远不会携带 `ErrorCode::Ok`。

## API 速查

所有函数位于命名空间 `base64_avx2`，线程安全且无状态；`base64_avx2::version` 为 `"2.0.0"`。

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

| 函数 | 行为 |
|---|---|
| `std::string encode(std::string_view input, EncodeOptions = {})` | 编码任意字节；仅在内存分配失败时失败。 |
| `std::size_t encode_into(std::span<char> output, std::string_view input, EncodeOptions = {})` | 编码到 `output`，返回写入字符数；容量不足时在写入前抛出 `OutputTooSmall`。 |
| `std::string decode(std::string_view input, DecodeOptions = {})` | 校验并解码；非法输入抛出 `base64_avx2::Error`。 |
| `std::size_t decode_into(std::span<char> output, std::string_view input, DecodeOptions = {})` | 校验并解码到 `output`，返回写入字节数；输入错误优先于 `OutputTooSmall`。 |
| `bool validate(std::string_view input, DecodeOptions = {}) noexcept` | 不抛异常的合法性校验；与 `decode` 始终一致。 |
| `constexpr std::size_t encoded_size(std::size_t n, bool padded = true) noexcept` | 精确编码长度。 |
| `constexpr std::size_t decoded_size_max(std::size_t n) noexcept` | 输入 `n` 个字符时解码缓冲区的安全上界。 |

`Standard` 使用 `A-Z a-z 0-9 + /`；`UrlSafe` 使用 `A-Z a-z 0-9 - _`。字母表不会自动识别。

### 填充策略

| 输入形式 | `Required` | `Optional` | `Omitted` |
|---|---|---|---|
| 带填充（`Zg==`、`Zm8=`、`Zm9v`） | 是 | 是 | 否 |
| 无填充（`Zg`、`Zm8`） | 否 | 是 | 是 |
| 长度错误（`Zg=`）或错位 `=` | 否 | 否 | 否 |

### Canonical 尾位与错误

`canonical = true`（默认）时，末尾不完整量子中未使用的低位必须为 0：`AB==` 与 `AAB=` 会在最后一个有效负载字符处报 `NonCanonical`。设为 `canonical = false` 可接受非零尾位。

| `ErrorCode` | 含义 | `index()` |
|---|---|---|
| `InvalidLength` | 长度不符合所选填充策略（越界的 `DecodePadding` 值也防御性归入此类）。 | `input.size()` |
| `InvalidCharacter` | 字节不属于当前字母表且不是 `=`。 | 出错字节位置 |
| `InvalidPadding` | `=` 位置错误，或末尾 `=` 超过两个。 | 出错字节位置 |
| `NonCanonical` | 末尾不完整量子的未使用低位非零。 | 最后一个有效负载字符位置 |
| `OutputTooSmall` | 输出缓冲区容量不足。 | `base64_avx2::npos` |

错误优先级：先检查长度/尾部填充串结构，再报告第一个非法负载字节，再检查 canonical 尾位，最后（仅 `decode_into`）检查输出容量。空输入合法并产生 0 字节。选项枚举必须使用已定义枚举值；越界 `Alphabet` 强转属于契约外行为。

## 构建与测试

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

- 零外部依赖的测试套件包含 **95 个测试、5,133,482 项检查**，通常在 10 秒内完成；覆盖 RFC 4648 向量、全部字节值、穷举长度与块边界、双字母表、全部填充策略、canonical、错误码/位置/优先级、缓冲区哨兵、独立 Python 生成向量、大输入 SHA-256 摘要、输入/输出前后 OS guard page、差分模糊与变异测试。
- CTest 运行两项测试：上述测试套件，以及编译门槛测试——它会以未启用 AVX2 选项的方式调用当前配置的编译器，并要求出现预期的编译失败信息。CI（`.github/workflows/ci.yml`）覆盖 Linux 上的 GCC 与 Clang、macOS x86-64 上的 AppleClang、Windows 上的 MSVC，以及 Linux 上通过 xmake 构建的 GCC；Linux GCC 任务还会验证安装包与 FetchContent 的消费流程。
- 以下参考测量通过 [Compiler Explorer](https://godbolt.org/) 执行服务完成（Intel Xeon Platinum 8488C、2 vCPU 共享沙箱、GCC 16.2、`-O3 -DNDEBUG -mavx2 -std=c++20`、Standard 字母表、6 轮独立运行 × 5 样本累计的 best-of-30），缓冲区 API 吞吐为：

| 输入 | `encode_into` | `decode_into` |
|---|---:|---:|
| 64 B | 5233 MiB/s | 3161 MiB/s |
| 1 KiB | 16274 MiB/s | 12653 MiB/s |
| 64 KiB | 17723 MiB/s | 15769 MiB/s |
| 1 MiB | 14827 MiB/s | 13716 MiB/s |
| 8 MiB | 9791 MiB/s | 12207 MiB/s |

共享执行实例存在噪声，因此若干单元格的六轮中位数低于表中数值；表格沿用此前的 best-of-30 口径。Compiler Explorer 是共享且异构的执行服务（执行宿主会在不同 Xeon 与 EPYC 型号之间变化）；吞吐量取决于 CPU、编译器、输入大小与系统负载，这些数值仅供参考。

## 实现与安全保证

- 公共头文件：[`include/base64_avx2.hpp`](include/base64_avx2.hpp)。源码：`src/codec.cpp`（API、错误、容量）、`src/kernel.hpp`（AVX2 门槛、填充规划、标量尾）、`src/avx2.cpp`（编码与解码内核）。
- 编码：每块 24 字节编码为 32 个字符；使用掩码、`vpmulhuw` 与 `vpmullw` 完成重叠加载 reshuffle；四块展开；12 字节 SIMD 尾；最后 0–11 字节与填充由标量尾处理。
- 解码：hash-LUT 融合校验与转换、128 字符展开循环、`vpmaddubsw`/`vpmaddwd` 打包（无需 `vpermd`）、精确尾安全存储、16 字符 SIMD 尾，以及用于精确定位错误位置的共享标量尾。
- 不越界读写调用者的输入/输出缓冲区；重叠写入仅在后继真实输出字节会覆盖重叠部分时使用，最后一块精确写入 24 或 12 字节。`validate`、`decode`、`decode_into` 运行同一内核，合法性判定始终一致。
- 公共头文件定义 API 与文档化行为；测试套件覆盖 RFC 4648 向量、填充策略、错误优先级与缓冲区边界保证。

## 许可证

本项目采用 **MIT + No Capture License（MITNC-1.1）**，SPDX 标识为 `LicenseRef-MITNC-1.1`，全文见 [`LICENSE`](LICENSE)。这是**源码可见（source-available）**许可证，并非 OSI 认证的开源许可证。非排除方（non-Excluded Party）可依许可证条款商用、修改与再分发；分发副本时须保留许可证全文、版权声明及源码中的 SPDX/Rights-Reserved 头。来自 aklomp/base64（BSD-2-Clause）与 simdutf（MIT）的算法/表材料仍适用其原始许可证，详见 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。