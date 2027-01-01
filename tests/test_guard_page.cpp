// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

// Boundary protection tests.
//
// On Windows and POSIX platforms (Linux and macOS), GuardRegion can place data
// in two guarded layouts:
//   * Tail (default): [accessible pages ... data ends here] [guard page]
//   * Front:          [guard page] [accessible pages ... data starts here]
//                     [guard page]
// The layout places a guard page immediately adjacent to the edge under test:
// any read past the input or write past the output span (in either direction)
// terminates the process with an access violation (Windows) or SIGSEGV (POSIX),
// turning an out-of-bounds access into a deterministic test failure. Other
// platforms fall back to 64-byte canary regions before and after the data
// (sentinel writes are detected; OS-enforced guards are unavailable).

#include "support/ref_base64.hpp"
#include "support/test_framework.hpp"
#include "support/test_helpers.hpp"

#include <base64_avx2.hpp>

#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#  define BASE64_AVX2_TEST_GUARD_WIN32 1
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#  define BASE64_AVX2_TEST_GUARD_POSIX 1
#  include <sys/mman.h>
#  include <unistd.h>
#  if !defined(MAP_ANONYMOUS) && defined(MAP_ANON)
#    define MAP_ANONYMOUS MAP_ANON
#  endif
#endif

using enum base64_avx2::Alphabet;
using enum base64_avx2::DecodePadding;
using enum base64_avx2::ErrorCode;

namespace {

std::string zeros(std::size_t count) { return std::string(count, '\0'); }

enum class GuardPlacement {
    Tail,  // Guard page immediately after the buffer end
    Front, // Guard page immediately before the buffer start, plus a back guard page
};

class GuardRegion {
public:
    explicit GuardRegion(std::size_t data_size,
                         [[maybe_unused]] GuardPlacement placement = GuardPlacement::Tail)
        : data_size_(data_size) {
#if defined(BASE64_AVX2_TEST_GUARD_WIN32)
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        const std::size_t page_size = static_cast<std::size_t>(info.dwPageSize);
        const std::size_t data_pages =
            data_size == 0 ? 1 : (data_size + page_size - 1) / page_size;
        if (placement == GuardPlacement::Front) {
            // [guard][accessible pages ...][guard]; data starts at the first
            // accessible byte so any access to data[-1] faults.
            const std::size_t total_bytes = (data_pages + 2) * page_size;
            base_ = static_cast<char*>(
                VirtualAlloc(nullptr, total_bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (base_ == nullptr) return;
            DWORD previous = 0;
            if (VirtualProtect(base_, page_size, PAGE_NOACCESS, &previous) == 0) {
                VirtualFree(base_, 0, MEM_RELEASE);
                base_ = nullptr;
                return;
            }
            if (VirtualProtect(base_ + (data_pages + 1) * page_size, page_size, PAGE_NOACCESS,
                               &previous) == 0) {
                VirtualFree(base_, 0, MEM_RELEASE);
                base_ = nullptr;
                return;
            }
            data_ = base_ + page_size;
        } else {
            // [accessible pages ... data ends here][guard]; data ends exactly at
            // the guard page so any access to data[size] faults.
            const std::size_t total_bytes = (data_pages + 1) * page_size;
            base_ = static_cast<char*>(
                VirtualAlloc(nullptr, total_bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
            if (base_ == nullptr) return;
            char* const guard_page = base_ + data_pages * page_size;
            DWORD previous = 0;
            if (VirtualProtect(guard_page, page_size, PAGE_NOACCESS, &previous) == 0) {
                VirtualFree(base_, 0, MEM_RELEASE);
                base_ = nullptr;
                return;
            }
            data_ = guard_page - data_size;
        }
#elif defined(BASE64_AVX2_TEST_GUARD_POSIX)
        const long page_size_raw = sysconf(_SC_PAGESIZE);
        if (page_size_raw <= 0) return;
        const std::size_t page_size = static_cast<std::size_t>(page_size_raw);
        const std::size_t data_pages =
            data_size == 0 ? 1 : (data_size + page_size - 1) / page_size;
        const bool front = placement == GuardPlacement::Front;
        const std::size_t total_bytes = (data_pages + (front ? 2 : 1)) * page_size;
        void* const mapping = mmap(nullptr, total_bytes, PROT_READ | PROT_WRITE,
                                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mapping == MAP_FAILED) return;
        char* const base = static_cast<char*>(mapping);
        char* const back_guard = base + (front ? data_pages + 1 : data_pages) * page_size;
        if (front && mprotect(base, page_size, PROT_NONE) != 0) {
            munmap(mapping, total_bytes);
            return;
        }
        if (mprotect(back_guard, page_size, PROT_NONE) != 0) {
            munmap(mapping, total_bytes);
            return;
        }
        mapping_ = base;
        mapping_bytes_ = total_bytes;
        data_ = front ? base + page_size : back_guard - data_size;
#else
        // Canary fallback: 64 bytes before and after the data region; both
        // placements use the same two-sided canaries.
        storage_.assign(data_size + 2 * kCanaryBytes, static_cast<char>(0xA5));
        data_ = storage_.data() + kCanaryBytes;
#endif
        ok_ = true;
    }

    ~GuardRegion() {
#if defined(BASE64_AVX2_TEST_GUARD_WIN32)
        if (base_ != nullptr) VirtualFree(base_, 0, MEM_RELEASE);
#elif defined(BASE64_AVX2_TEST_GUARD_POSIX)
        if (mapping_ != nullptr) munmap(mapping_, mapping_bytes_);
#endif
    }

    GuardRegion(const GuardRegion&) = delete;
    GuardRegion& operator=(const GuardRegion&) = delete;

    [[nodiscard]] bool ok() const noexcept { return ok_; }
    [[nodiscard]] char* data() noexcept { return data_; }
    [[nodiscard]] const char* data() const noexcept { return data_; }
    [[nodiscard]] std::size_t size() const noexcept { return data_size_; }

    [[nodiscard]] std::span<char> span() noexcept {
        return std::span<char>(data_, data_size_);
    }
    [[nodiscard]] std::span<const char> span() const noexcept {
        return std::span<const char>(data_, data_size_);
    }
    [[nodiscard]] std::string_view view() const noexcept {
        return std::string_view(data_, data_size_);
    }

    void fill(char value) noexcept {
        if (data_size_ != 0) {
            std::memset(data_, static_cast<unsigned char>(value), data_size_);
        }
    }

    // Guard pages: violations fault in the OS; reaching this point means intact.
    // Fallback: verify both canary regions are unchanged.
    [[nodiscard]] bool guards_intact() const noexcept {
#if defined(BASE64_AVX2_TEST_GUARD_WIN32) || defined(BASE64_AVX2_TEST_GUARD_POSIX)
        return true;
#else
        for (std::size_t i = 0; i < kCanaryBytes; ++i) {
            if (static_cast<unsigned char>(storage_[i]) != 0xA5u) return false;
            if (static_cast<unsigned char>(storage_[storage_.size() - 1 - i]) != 0xA5u) {
                return false;
            }
        }
        return true;
#endif
    }

private:
    char* data_ = nullptr;
    std::size_t data_size_ = 0;
    bool ok_ = false;
#if defined(BASE64_AVX2_TEST_GUARD_WIN32)
    char* base_ = nullptr;
#elif defined(BASE64_AVX2_TEST_GUARD_POSIX)
    char* mapping_ = nullptr;
    std::size_t mapping_bytes_ = 0;
#else
    static constexpr std::size_t kCanaryBytes = 64;
    std::vector<char> storage_;
#endif
};

std::string copy_region(const GuardRegion& region) {
    if (region.size() == 0) return std::string();
    return std::string(region.data(), region.size());
}

} // namespace

TEST(GuardPage, EncodeReadsStopAtInputPageBoundary) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 22, 23, 24, 25, 26, 31, 32, 33,
                                   47, 48, 49, 63, 64, 65, 95, 96, 97, 127, 128, 129, 255, 256,
                                   257, 511, 512, 513, 1023, 1024, 1025};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6700u + static_cast<unsigned>(length));
        GuardRegion input(length);
        REQUIRE(input.ok());
        if (length != 0) std::memcpy(input.data(), data.data(), length);
        const std::string_view view = input.view();
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);
                EXPECT_EQ(base64_avx2::encode(view, {alphabet, padded}), expected) << ctx;
                EXPECT_EQ(base64_avx2::encoded_size(length, padded), expected.size()) << ctx;
            }
        }
        EXPECT_TRUE(input.guards_intact());
    }
}

TEST(GuardPage, EncodeIntoWritesStopAtOutputPageBoundary) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 23, 24, 25, 31, 32, 33, 47, 48, 49, 63,
                                   64, 65, 95, 96, 97, 127, 128, 129, 255, 256, 257, 511, 512,
                                   513, 1023, 1024, 1025};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6800u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);
                REQUIRE_EQ(required, expected.size());

                // Exact capacity: the last written byte touches the guard page.
                {
                    GuardRegion output(required);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written = base64_avx2::encode_into(output.span(), data, options);
                    EXPECT_EQ(written, required) << ctx;
                    EXPECT_EQ(std::string_view(output.data(), required),
                              std::string_view(expected))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }

                // Extra capacity: the span ends at the guard page and the tail sentinel
                // must remain untouched.
                for (const std::size_t extra : {std::size_t{1}, std::size_t{7}, std::size_t{8},
                                                std::size_t{13}, std::size_t{32}}) {
                    GuardRegion output(required + extra);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written = base64_avx2::encode_into(output.span(), data, options);
                    EXPECT_EQ(written, required) << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data(), required),
                              std::string_view(expected))
                        << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data() + required, extra),
                              std::string(extra, '\xCD'))
                        << ctx << " extra=" << extra;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }

                // Too small: throws OutputTooSmall and writes nothing.
                if (required > 0) {
                    GuardRegion output(required - 1);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::encode_into(output.span(), data, options);
                    });
                    EXPECT_TRUE(report.threw) << ctx;
                    EXPECT_TRUE(report.is_base64_error) << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(OutputTooSmall)) << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos) << ctx;
                        EXPECT_NE(report.message.find(std::to_string(required)), std::string::npos)
                            << ctx;
                    }
                    EXPECT_EQ(std::string_view(output.data(), required - 1),
                              std::string(required - 1, '\xCD'))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
            }
        }
    }
}

TEST(GuardPage, DecodeReadsStopAtInputPageBoundary) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 23, 24, 25, 26, 31,
                                   32, 33, 34, 35, 36, 47, 48, 49, 63, 64, 65, 66, 67, 95, 96,
                                   97, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1023, 1024,
                                   1025};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6900u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                GuardRegion input(encoded.size());
                REQUIRE(input.ok());
                if (!encoded.empty()) std::memcpy(input.data(), encoded.data(), encoded.size());
                const std::string_view view = input.view();
                for (const base64_avx2::DecodePadding padding : {Required, Optional, Omitted}) {
                    for (const bool canonical : {true, false}) {
                        const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
                        const ref::DecodeOutcome expected =
                            ref::decode(view, alphabet, padding, canonical);
                        const std::string ctx = testhelp::decode_context(alphabet, padding, canonical) +
                                                " input=" + testfw::describe(view);
                        EXPECT_EQ(base64_avx2::validate(view, options), expected.ok) << ctx;
                        const testhelp::DecodeCall call = testhelp::call_decode(view, options);
                        EXPECT_EQ(call.threw, !expected.ok) << ctx;
                        if (expected.ok) {
                            EXPECT_FALSE(call.threw) << ctx;
                            if (!call.threw) EXPECT_EQ(call.value, expected.output) << ctx;
                            std::string output(expected.output.size(), '\xCD');
                            const std::size_t written = base64_avx2::decode_into(
                                std::span<char>(output.data(), output.size()), view, options);
                            EXPECT_EQ(written, expected.output.size()) << ctx;
                            EXPECT_EQ(output, expected.output) << ctx;
                        } else if (call.threw && call.is_base64_error) {
                            EXPECT_EQ(static_cast<int>(call.code),
                                      static_cast<int>(expected.code)) << ctx;
                            EXPECT_EQ(call.index, expected.index) << ctx;
                        }
                    }
                }
                EXPECT_TRUE(input.guards_intact()) << testhelp::encode_context(alphabet, padded);
            }
        }
    }

    // Explicit error cases whose last byte (or invalid character) sits directly
    // before the guard page: validate/decode/decode_into must report the exact
    // error without reading past the end.
    const auto check_invalid = [](const std::string& text, base64_avx2::DecodePadding padding,
                                  base64_avx2::ErrorCode code, std::size_t index) {
        GuardRegion region(text.size());
        REQUIRE(region.ok());
        if (!text.empty()) std::memcpy(region.data(), text.data(), text.size());
        const std::string_view view = region.view();
        const base64_avx2::DecodeOptions options{Standard, padding, true};
        const std::string ctx = std::string("input=") + testfw::describe(text) + " " +
                                testhelp::decode_context(Standard, padding, true);
        EXPECT_FALSE(base64_avx2::validate(view, options)) << ctx;
        const testhelp::DecodeCall call = testhelp::call_decode(view, options);
        EXPECT_TRUE(call.threw) << ctx;
        if (call.threw) {
            EXPECT_TRUE(call.is_base64_error) << ctx;
            if (call.is_base64_error) {
                EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(code)) << ctx;
                EXPECT_EQ(call.index, index) << ctx;
            }
        }
        std::string output(128, '\xCD');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(std::span<char>(output.data(), output.size()), view, options);
        });
        EXPECT_TRUE(report.is_base64_error) << ctx;
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(code)) << ctx;
            EXPECT_EQ(report.index, index) << ctx;
        }
        EXPECT_TRUE(region.guards_intact()) << ctx;
    };

    {
        std::string text(64, 'A');
        text.back() = '$';
        check_invalid(text, Required, InvalidCharacter, 63);
        check_invalid(text, Optional, InvalidCharacter, 63);
        check_invalid(text, Omitted, InvalidCharacter, 63);
        text.back() = '=';
        check_invalid(text, Omitted, InvalidPadding, 63);
    }
    for (const std::string& text : {std::string(64, 'A') + "$", std::string(64, 'A') + "="}) {
        check_invalid(text, Required, InvalidLength, 65);
        check_invalid(text, Optional, InvalidLength, 65);
        check_invalid(text, Omitted, InvalidLength, 65);
    }
    {
        const std::string text = std::string(64, 'A') + "==";
        check_invalid(text, Required, InvalidLength, 66);
        check_invalid(text, Optional, InvalidLength, 66);
        check_invalid(text, Omitted, InvalidPadding, 64);
    }
    {
        const std::string text = std::string(32, 'A') + "AB==";
        check_invalid(text, Required, NonCanonical, 33);
        check_invalid(text, Optional, NonCanonical, 33);
        // canonical == false must accept it; 32 'A' -> 24 zero bytes, "AB" -> one 0x00.
        GuardRegion region(text.size());
        REQUIRE(region.ok());
        std::memcpy(region.data(), text.data(), text.size());
        const std::string_view view = region.view();
        const base64_avx2::DecodeOptions permissive{Standard, Required, false};
        EXPECT_TRUE(base64_avx2::validate(view, permissive));
        EXPECT_EQ(base64_avx2::decode(view, permissive), zeros(25));
        EXPECT_TRUE(region.guards_intact());
    }
    {
        const std::string text = std::string(32, 'A') + "AB$=";
        check_invalid(text, Required, InvalidCharacter, 34);
        check_invalid(text, Optional, InvalidCharacter, 34);
    }
}

TEST(GuardPage, DecodeIntoWritesStopAtOutputPageBoundary) {
    const std::size_t lengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 23, 24, 25, 31, 32, 33, 34, 35,
                                   36, 47, 48, 49, 63, 64, 65, 66, 67, 95, 96, 97, 100, 127,
                                   128, 129, 255, 256, 257, 511, 512, 513, 1023, 1024, 1025};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6A00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodeOptions options{alphabet, padded ? Required : Omitted, true};
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);
                for (const std::size_t extra : {std::size_t{0}, std::size_t{1}, std::size_t{7},
                                                std::size_t{8}, std::size_t{13}, std::size_t{16},
                                                std::size_t{31}, std::size_t{32}, std::size_t{33},
                                                std::size_t{64}}) {
                    GuardRegion output(length + extra);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written =
                        base64_avx2::decode_into(output.span(), encoded, options);
                    EXPECT_EQ(written, length) << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data(), length), std::string_view(data))
                        << ctx << " extra=" << extra;
                    if (extra != 0) {
                        EXPECT_EQ(std::string_view(output.data() + length, extra),
                                  std::string(extra, '\xCD'))
                            << ctx << " extra=" << extra;
                    }
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
                if (length > 0) {
                    GuardRegion output(length - 1);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::decode_into(output.span(), encoded, options);
                    });
                    EXPECT_TRUE(report.threw) << ctx;
                    EXPECT_TRUE(report.is_base64_error) << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(OutputTooSmall)) << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos) << ctx;
                        EXPECT_NE(report.message.find(std::to_string(length)), std::string::npos)
                            << ctx;
                    }
                    EXPECT_EQ(std::string_view(output.data(), length - 1),
                              std::string(length - 1, '\xCD'))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
            }
        }
    }
}

TEST(GuardPage, EncodeAndDecodeWithBothBuffersAtPageBoundaries) {
    const std::size_t lengths[] = {1, 2, 3, 23, 24, 25, 31, 32, 33, 34, 35, 36, 47, 48, 49,
                                   63, 64, 65, 95, 96, 97, 127, 128, 129, 255, 256, 257, 511,
                                   512, 513, 1023, 1024, 1025};
    for (const std::size_t length : lengths) {
        const std::string data = testhelp::pattern_bytes(length, 0x6B00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " length=" + std::to_string(length);

                // Encoding with the input and the output both ending at a page boundary.
                GuardRegion input(length);
                REQUIRE(input.ok());
                std::memcpy(input.data(), data.data(), length);
                GuardRegion encoded_output(required);
                REQUIRE(encoded_output.ok());
                encoded_output.fill('\xCD');
                const std::size_t encode_written = base64_avx2::encode_into(
                    encoded_output.span(), input.view(), {alphabet, padded});
                EXPECT_EQ(encode_written, required) << ctx;
                EXPECT_EQ(std::string_view(encoded_output.data(), required),
                          std::string_view(expected))
                    << ctx;
                EXPECT_TRUE(input.guards_intact()) << ctx;
                EXPECT_TRUE(encoded_output.guards_intact()) << ctx;

                // Decoding with the encoded input and a larger output span, both ending
                // at page boundaries. The trailing 13 sentinel bytes must stay untouched.
                const std::string encoded = copy_region(encoded_output);
                GuardRegion encoded_input(encoded.size());
                REQUIRE(encoded_input.ok());
                std::memcpy(encoded_input.data(), encoded.data(), encoded.size());
                constexpr std::size_t kExtra = 13;
                GuardRegion decoded_output(length + kExtra);
                REQUIRE(decoded_output.ok());
                decoded_output.fill('\xCD');
                const std::size_t decode_written = base64_avx2::decode_into(
                    decoded_output.span(), encoded_input.view(),
                    {alphabet, padded ? Required : Omitted, true});
                EXPECT_EQ(decode_written, length) << ctx;
                EXPECT_EQ(std::string_view(decoded_output.data(), length),
                          std::string_view(data))
                    << ctx;
                EXPECT_EQ(std::string_view(decoded_output.data() + length, kExtra),
                          std::string(kExtra, '\xCD'))
                    << ctx;
                EXPECT_TRUE(encoded_input.guards_intact()) << ctx;
                EXPECT_TRUE(decoded_output.guards_intact()) << ctx;
            }
        }
    }
}

namespace {

// Lengths requested by the independent review (0, 1, 11/12/13, 15/16/17,
// 23/24/25, 31/32/33, 63/64/65, 127/128/129) plus block and page edges. 3072
// bytes encode to exactly 4096 padded characters and 4096 bytes fill one page,
// so in the Front layout the trailing guard page is adjacent to the data end
// for those sizes as well.
constexpr std::size_t kFrontLengths[] = {
    0, 1, 2, 3, 4, 5, 11, 12, 13, 15, 16, 17, 23, 24, 25, 31, 32, 33, 47, 48, 49,
    63, 64, 65, 95, 96, 97, 127, 128, 129, 255, 256, 257, 1023, 1024, 1025, 3072, 4096};

} // namespace

TEST(GuardPage, EncodeReadsStopAtInputFrontBoundary) {
    for (const std::size_t length : kFrontLengths) {
        const std::string data =
            testhelp::pattern_bytes(length, 0x6C00u + static_cast<unsigned>(length));
        GuardRegion input(length, GuardPlacement::Front);
        REQUIRE(input.ok());
        if (length != 0) std::memcpy(input.data(), data.data(), length);
        const std::string_view view = input.view();
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " front-input length=" + std::to_string(length);
                EXPECT_EQ(base64_avx2::encode(view, options), expected) << ctx;
                EXPECT_EQ(base64_avx2::encoded_size(length, padded), expected.size()) << ctx;
                std::string output(expected.size(), '\xCD');
                const std::size_t written = base64_avx2::encode_into(
                    std::span<char>(output.data(), output.size()), view, options);
                EXPECT_EQ(written, expected.size()) << ctx;
                EXPECT_EQ(output, expected) << ctx;
            }
        }
        EXPECT_TRUE(input.guards_intact());
    }
}

TEST(GuardPage, EncodeIntoWritesStopAtOutputFrontBoundary) {
    for (const std::size_t length : kFrontLengths) {
        const std::string data =
            testhelp::pattern_bytes(length, 0x6D00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const base64_avx2::EncodeOptions options{alphabet, padded};
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " front-output length=" + std::to_string(length);
                REQUIRE_EQ(required, expected.size());

                // Exact capacity: the first written byte is at the accessible page start.
                {
                    GuardRegion output(required, GuardPlacement::Front);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written = base64_avx2::encode_into(output.span(), data, options);
                    EXPECT_EQ(written, required) << ctx;
                    EXPECT_EQ(std::string_view(output.data(), required),
                              std::string_view(expected))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }

                // Extra capacity: the span still starts at the page start and the tail
                // sentinel must remain untouched.
                for (const std::size_t extra : {std::size_t{1}, std::size_t{7}, std::size_t{8},
                                                std::size_t{13}, std::size_t{32}}) {
                    GuardRegion output(required + extra, GuardPlacement::Front);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written = base64_avx2::encode_into(output.span(), data, options);
                    EXPECT_EQ(written, required) << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data(), required),
                              std::string_view(expected))
                        << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data() + required, extra),
                              std::string(extra, '\xCD'))
                        << ctx << " extra=" << extra;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }

                // Too small: throws OutputTooSmall and writes nothing before or after the span.
                if (required > 0) {
                    GuardRegion output(required - 1, GuardPlacement::Front);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::encode_into(output.span(), data, options);
                    });
                    EXPECT_TRUE(report.threw) << ctx;
                    EXPECT_TRUE(report.is_base64_error) << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(OutputTooSmall)) << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos) << ctx;
                        EXPECT_NE(report.message.find(std::to_string(required)), std::string::npos)
                            << ctx;
                    }
                    EXPECT_EQ(std::string_view(output.data(), required - 1),
                              std::string(required - 1, '\xCD'))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
            }
        }
    }
}

TEST(GuardPage, DecodeReadsStopAtInputFrontBoundary) {
    for (const std::size_t length : kFrontLengths) {
        const std::string data =
            testhelp::pattern_bytes(length, 0x6E00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                GuardRegion input(encoded.size(), GuardPlacement::Front);
                REQUIRE(input.ok());
                if (!encoded.empty()) std::memcpy(input.data(), encoded.data(), encoded.size());
                const std::string_view view = input.view();
                for (const base64_avx2::DecodePadding padding : {Required, Optional, Omitted}) {
                    for (const bool canonical : {true, false}) {
                        const base64_avx2::DecodeOptions options{alphabet, padding, canonical};
                        const ref::DecodeOutcome expected =
                            ref::decode(view, alphabet, padding, canonical);
                        const std::string ctx =
                            testhelp::decode_context(alphabet, padding, canonical) +
                            " front-input input=" + testfw::describe(view);
                        EXPECT_EQ(base64_avx2::validate(view, options), expected.ok) << ctx;
                        const testhelp::DecodeCall call = testhelp::call_decode(view, options);
                        EXPECT_EQ(call.threw, !expected.ok) << ctx;
                        if (expected.ok) {
                            EXPECT_FALSE(call.threw) << ctx;
                            if (!call.threw) EXPECT_EQ(call.value, expected.output) << ctx;
                            std::string output(expected.output.size(), '\xCD');
                            const std::size_t written = base64_avx2::decode_into(
                                std::span<char>(output.data(), output.size()), view, options);
                            EXPECT_EQ(written, expected.output.size()) << ctx;
                            EXPECT_EQ(output, expected.output) << ctx;
                        } else if (call.threw && call.is_base64_error) {
                            EXPECT_EQ(static_cast<int>(call.code),
                                      static_cast<int>(expected.code)) << ctx;
                            EXPECT_EQ(call.index, expected.index) << ctx;
                        }
                    }
                }
                EXPECT_TRUE(input.guards_intact())
                    << testhelp::encode_context(alphabet, padded)
                    << " length=" << length;
            }
        }
    }

    // Explicit error cases whose offending byte is the very first byte of the
    // front-guarded input, so no read before the buffer start is allowed.
    const auto check_front_invalid = [](const std::string& text, base64_avx2::DecodePadding padding,
                                        base64_avx2::ErrorCode code, std::size_t index) {
        GuardRegion region(text.size(), GuardPlacement::Front);
        REQUIRE(region.ok());
        if (!text.empty()) std::memcpy(region.data(), text.data(), text.size());
        const std::string_view view = region.view();
        const base64_avx2::DecodeOptions options{Standard, padding, true};
        const std::string ctx = std::string("front-invalid input=") + testfw::describe(text) +
                                " " + testhelp::decode_context(Standard, padding, true);
        EXPECT_FALSE(base64_avx2::validate(view, options)) << ctx;
        const testhelp::DecodeCall call = testhelp::call_decode(view, options);
        EXPECT_TRUE(call.threw) << ctx;
        if (call.threw) {
            EXPECT_TRUE(call.is_base64_error) << ctx;
            if (call.is_base64_error) {
                EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(code)) << ctx;
                EXPECT_EQ(call.index, index) << ctx;
            }
        }
        std::string output(128, '\xCD');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(std::span<char>(output.data(), output.size()), view, options);
        });
        EXPECT_TRUE(report.is_base64_error) << ctx;
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(code)) << ctx;
            EXPECT_EQ(report.index, index) << ctx;
        }
        EXPECT_TRUE(region.guards_intact()) << ctx;
    };

    {
        std::string text(64, 'A');
        text.front() = '$';
        check_front_invalid(text, Required, InvalidCharacter, 0);
        check_front_invalid(text, Optional, InvalidCharacter, 0);
        check_front_invalid(text, Omitted, InvalidCharacter, 0);
        text.front() = '=';
        check_front_invalid(text, Required, InvalidPadding, 0);
        check_front_invalid(text, Optional, InvalidPadding, 0);
        check_front_invalid(text, Omitted, InvalidPadding, 0);
    }
    {
        // First-byte invalid character wins even with trailing padding or padding
        // errors at the end of the input.
        std::string text(64, 'A');
        text.front() = '$';
        text[63] = '=';
        check_front_invalid(text, Required, InvalidCharacter, 0);
        check_front_invalid(text, Optional, InvalidCharacter, 0);
        check_front_invalid(text, Omitted, InvalidCharacter, 0);

        text.assign(64, 'A');
        text.front() = '=';
        text[62] = '=';
        text[63] = '=';
        check_front_invalid(text, Required, InvalidPadding, 0);
        check_front_invalid(text, Optional, InvalidPadding, 0);
        check_front_invalid(text, Omitted, InvalidPadding, 0);

        // Structural length error precedes the first-byte invalid character.
        std::string length_error(65, 'A');
        length_error.front() = '$';
        check_front_invalid(length_error, Required, InvalidLength, 65);
        check_front_invalid(length_error, Optional, InvalidLength, 65);
        check_front_invalid(length_error, Omitted, InvalidLength, 65);
    }
    {
        // Non-canonical trailing bits with the input starting right after the guard.
        GuardRegion region(4, GuardPlacement::Front);
        REQUIRE(region.ok());
        std::memcpy(region.data(), "AB==", 4);
        const std::string_view view = region.view();
        const base64_avx2::DecodeOptions strict{Standard, Required, true};
        const base64_avx2::DecodeOptions permissive{Standard, Required, false};
        EXPECT_FALSE(base64_avx2::validate(view, strict));
        const testhelp::DecodeCall call = testhelp::call_decode(view, strict);
        EXPECT_TRUE(call.is_base64_error);
        if (call.is_base64_error) {
            EXPECT_EQ(static_cast<int>(call.code), static_cast<int>(NonCanonical));
            EXPECT_EQ(call.index, std::size_t{1});
        }
        EXPECT_TRUE(base64_avx2::validate(view, permissive));
        EXPECT_EQ(base64_avx2::decode(view, permissive), zeros(1));
        EXPECT_TRUE(region.guards_intact());
    }
}

TEST(GuardPage, DecodeIntoWritesStopAtOutputFrontBoundary) {
    for (const std::size_t length : kFrontLengths) {
        const std::string data =
            testhelp::pattern_bytes(length, 0x6F00u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::string encoded = base64_avx2::encode(data, {alphabet, padded});
                const base64_avx2::DecodeOptions options{alphabet, padded ? Required : Omitted, true};
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " front-output length=" + std::to_string(length);
                for (const std::size_t extra : {std::size_t{0}, std::size_t{1}, std::size_t{7},
                                                std::size_t{8}, std::size_t{13}, std::size_t{16},
                                                std::size_t{31}, std::size_t{32}, std::size_t{33},
                                                std::size_t{64}}) {
                    GuardRegion output(length + extra, GuardPlacement::Front);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const std::size_t written =
                        base64_avx2::decode_into(output.span(), encoded, options);
                    EXPECT_EQ(written, length) << ctx << " extra=" << extra;
                    EXPECT_EQ(std::string_view(output.data(), length), std::string_view(data))
                        << ctx << " extra=" << extra;
                    if (extra != 0) {
                        EXPECT_EQ(std::string_view(output.data() + length, extra),
                                  std::string(extra, '\xCD'))
                            << ctx << " extra=" << extra;
                    }
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
                if (length > 0) {
                    GuardRegion output(length - 1, GuardPlacement::Front);
                    REQUIRE(output.ok());
                    output.fill('\xCD');
                    const testfw::ErrorReport report = testfw::capture_error([&]() {
                        base64_avx2::decode_into(output.span(), encoded, options);
                    });
                    EXPECT_TRUE(report.threw) << ctx;
                    EXPECT_TRUE(report.is_base64_error) << ctx;
                    if (report.is_base64_error) {
                        EXPECT_EQ(static_cast<int>(report.code),
                                  static_cast<int>(OutputTooSmall)) << ctx;
                        EXPECT_EQ(report.index, base64_avx2::npos) << ctx;
                        EXPECT_NE(report.message.find("required"), std::string::npos) << ctx;
                        EXPECT_NE(report.message.find(std::to_string(length)), std::string::npos)
                            << ctx;
                    }
                    EXPECT_EQ(std::string_view(output.data(), length - 1),
                              std::string(length - 1, '\xCD'))
                        << ctx;
                    EXPECT_TRUE(output.guards_intact()) << ctx;
                }
            }
        }
    }

    // OutputTooSmall with a zero-length front-guarded span; the pointer sits at the
    // start of the accessible page and must not be touched.
    {
        GuardRegion output(0, GuardPlacement::Front);
        REQUIRE(output.ok());
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(output.span(), "Zm9v", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(OutputTooSmall));
            EXPECT_EQ(report.index, base64_avx2::npos);
            EXPECT_NE(report.message.find("required"), std::string::npos);
            EXPECT_NE(report.message.find("3"), std::string::npos);
        }
        EXPECT_TRUE(output.guards_intact());
    }
    // Input errors take precedence over OutputTooSmall with a front-guarded output.
    {
        GuardRegion output(4, GuardPlacement::Front);
        REQUIRE(output.ok());
        output.fill('\xCD');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(output.span(), "AB==", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(NonCanonical));
            EXPECT_EQ(report.index, std::size_t{1});
        }
        EXPECT_TRUE(output.guards_intact());
    }
    {
        GuardRegion output(8, GuardPlacement::Front);
        REQUIRE(output.ok());
        output.fill('\xCD');
        const testfw::ErrorReport report = testfw::capture_error([&]() {
            base64_avx2::decode_into(output.span(), "$AAA", {Standard, Required, true});
        });
        EXPECT_TRUE(report.is_base64_error);
        if (report.is_base64_error) {
            EXPECT_EQ(static_cast<int>(report.code), static_cast<int>(InvalidCharacter));
            EXPECT_EQ(report.index, std::size_t{0});
        }
        EXPECT_TRUE(output.guards_intact());
    }
}

TEST(GuardPage, EncodeAndDecodeWithBothBuffersAtFrontPageBoundaries) {
    for (const std::size_t length : kFrontLengths) {
        const std::string data =
            testhelp::pattern_bytes(length, 0x7000u + static_cast<unsigned>(length));
        for (const base64_avx2::Alphabet alphabet : {Standard, UrlSafe}) {
            for (const bool padded : {true, false}) {
                const std::size_t required = base64_avx2::encoded_size(length, padded);
                const std::string expected = ref::encode(data, alphabet, padded);
                const std::string ctx = testhelp::encode_context(alphabet, padded) +
                                        " front-both length=" + std::to_string(length);

                // Encoding with the input and output both starting at a guard page.
                GuardRegion input(length, GuardPlacement::Front);
                REQUIRE(input.ok());
                if (length != 0) std::memcpy(input.data(), data.data(), length);
                GuardRegion encoded_output(required, GuardPlacement::Front);
                REQUIRE(encoded_output.ok());
                encoded_output.fill('\xCD');
                const std::size_t encode_written = base64_avx2::encode_into(
                    encoded_output.span(), input.view(), {alphabet, padded});
                EXPECT_EQ(encode_written, required) << ctx;
                EXPECT_EQ(std::string_view(encoded_output.data(), required),
                          std::string_view(expected))
                    << ctx;
                EXPECT_TRUE(input.guards_intact()) << ctx;
                EXPECT_TRUE(encoded_output.guards_intact()) << ctx;

                // Decoding with the encoded input and a larger output span, both starting
                // at a guard page. The trailing 13 sentinel bytes must stay untouched.
                const std::string encoded = copy_region(encoded_output);
                GuardRegion encoded_input(encoded.size(), GuardPlacement::Front);
                REQUIRE(encoded_input.ok());
                if (!encoded.empty()) std::memcpy(encoded_input.data(), encoded.data(), encoded.size());
                constexpr std::size_t kExtra = 13;
                GuardRegion decoded_output(length + kExtra, GuardPlacement::Front);
                REQUIRE(decoded_output.ok());
                decoded_output.fill('\xCD');
                const std::size_t decode_written = base64_avx2::decode_into(
                    decoded_output.span(), encoded_input.view(),
                    {alphabet, padded ? Required : Omitted, true});
                EXPECT_EQ(decode_written, length) << ctx;
                EXPECT_EQ(std::string_view(decoded_output.data(), length),
                          std::string_view(data))
                    << ctx;
                EXPECT_EQ(std::string_view(decoded_output.data() + length, kExtra),
                          std::string(kExtra, '\xCD'))
                    << ctx;
                EXPECT_TRUE(encoded_input.guards_intact()) << ctx;
                EXPECT_TRUE(decoded_output.guards_intact()) << ctx;

                // Mixed layouts for representative sizes: one buffer front-guarded,
                // the other tail-guarded.
                if (length == 0 || length == 1 || length == 24 || length == 32 ||
                    length == 33 || length == 64 || length == 128 || length == 1024) {
                    GuardRegion tail_input(length, GuardPlacement::Tail);
                    REQUIRE(tail_input.ok());
                    if (length != 0) std::memcpy(tail_input.data(), data.data(), length);
                    GuardRegion front_output(required, GuardPlacement::Front);
                    REQUIRE(front_output.ok());
                    front_output.fill('\xCD');
                    const std::size_t mixed_written = base64_avx2::encode_into(
                        front_output.span(), tail_input.view(), {alphabet, padded});
                    EXPECT_EQ(mixed_written, required) << ctx << " mixed tail-in/front-out";
                    EXPECT_EQ(std::string_view(front_output.data(), required),
                              std::string_view(expected))
                        << ctx << " mixed tail-in/front-out";
                    EXPECT_TRUE(tail_input.guards_intact()) << ctx;
                    EXPECT_TRUE(front_output.guards_intact()) << ctx;

                    GuardRegion front_input(length, GuardPlacement::Front);
                    REQUIRE(front_input.ok());
                    if (length != 0) std::memcpy(front_input.data(), data.data(), length);
                    GuardRegion tail_output(required, GuardPlacement::Tail);
                    REQUIRE(tail_output.ok());
                    tail_output.fill('\xCD');
                    const std::size_t mixed_written2 = base64_avx2::encode_into(
                        tail_output.span(), front_input.view(), {alphabet, padded});
                    EXPECT_EQ(mixed_written2, required) << ctx << " mixed front-in/tail-out";
                    EXPECT_EQ(std::string_view(tail_output.data(), required),
                              std::string_view(expected))
                        << ctx << " mixed front-in/tail-out";
                    EXPECT_TRUE(front_input.guards_intact()) << ctx;
                    EXPECT_TRUE(tail_output.guards_intact()) << ctx;
                }
            }
        }
    }
}
