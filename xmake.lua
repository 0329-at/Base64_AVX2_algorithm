-- SPDX-License-Identifier: LicenseRef-MITNC-1.1
-- Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

-- Companion build script for GCC, Clang and MinGW toolchains.
-- MSVC users should use CMake, which passes /arch:AVX2 to the library target.

add_rules("mode.debug", "mode.release")

set_warnings("all")
set_languages("c++20")
set_encodings("utf-8")

option("tests")
    set_default(true)
    set_description("Build the self-contained test suite")
option_end()

target("base64_avx2")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_headerfiles("include/base64_avx2.hpp")
    add_files("src/codec.cpp", "src/avx2.cpp")
    add_cxflags("-mavx2")

if has_config("tests") then
    target("base64_avx2_tests")
        set_kind("binary")
        add_includedirs("include")
        add_includedirs("tests")
        add_files("tests/*.cpp")
        add_deps("base64_avx2", {public = true})
        add_tests("base64_avx2_tests")
end
