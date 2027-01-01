-- SPDX-License-Identifier: LicenseRef-MITNC-1.1
-- Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

-- xmake build configuration for GCC, Clang, AppleClang, MSVC and MinGW.

add_rules("mode.debug", "mode.release")

set_warnings("all")
set_languages("c++20")
set_encodings("utf-8")

option("tests")
    set_default(true)
    set_description("Build the self-contained test suite")
option_end()

option("exceptions")
    set_default(true)
    set_description("Enable C++ exceptions; disable to build no-exception mode")
option_end()

target("base64_avx2")
    set_kind("static")
    add_includedirs("include", {public = true})
    add_headerfiles("include/base64_avx2.hpp")
    add_files("src/codec.cpp", "src/avx2.cpp")
    if has_config("exceptions") then
        add_defines("BASE64_AVX2_NO_EXCEPTIONS=0", {public = true})
    else
        add_defines("BASE64_AVX2_NO_EXCEPTIONS=1", {public = true})
    end
    on_config(function (target)
        if not is_arch("x64", "x86_64") then
            raise("base64-avx2 requires an x86-64 target")
        end
        local flag = "-mavx2"
        if target:has_tool("cxx", "cl", "clang_cl") then
            flag = "/arch:AVX2"
        end
        if not target:has_cxxflags(flag) then
            raise("base64-avx2 requires a compiler with AVX2 code-generation support (" .. flag .. ")")
        end
        target:add("cxflags", flag)
        if not has_config("exceptions") then
            if target:has_tool("cxx", "cl", "clang_cl") then
                target:add("cxflags", "/EHs-c-", {public = true})
                target:add("defines", "_HAS_EXCEPTIONS=0", {public = true})
            else
                target:add("cxflags", "-fno-exceptions", {public = true})
            end
        end
    end)

if has_config("tests") then
    if has_config("exceptions") then
        target("base64_avx2_tests")
            set_kind("binary")
            add_includedirs("include")
            add_includedirs("tests")
            add_files("tests/*.cpp")
            add_deps("base64_avx2", {public = true})
            add_tests("base64_avx2_tests")
    else
        target("base64_avx2_no_exceptions_smoke")
            set_kind("binary")
            add_includedirs("include")
            add_files("tests/no_exceptions/smoke.cpp")
            add_deps("base64_avx2", {public = true})
            add_tests("base64_avx2_no_exceptions_smoke")
    end
end
