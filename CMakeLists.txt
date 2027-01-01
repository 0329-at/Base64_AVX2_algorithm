# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

cmake_minimum_required(VERSION 3.20)

project(base64_avx2 VERSION 2.0.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(BASE64_AVX2_TOP_LEVEL ON)
else()
    set(BASE64_AVX2_TOP_LEVEL OFF)
endif()

option(BASE64_AVX2_BUILD_TESTS "Build the self-contained test suite" ${BASE64_AVX2_TOP_LEVEL})
option(BASE64_AVX2_ENABLE_EXCEPTIONS
    "Enable C++ exceptions; OFF builds a no-exception library and propagates matching settings" ON)
option(BASE64_AVX2_BUILD_FUZZERS
    "Build Clang libFuzzer differential harnesses (requires BASE64_AVX2_BUILD_TESTS=OFF)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR
        "base64-avx2 requires an x86-64 target: AVX2 is a compile-time requirement. "
        "The library performs no runtime CPU detection and has no scalar fallback.")
endif()

# Let the build system verify that the compiler can generate AVX2 code. This
# checks toolchain support at configure time; the application remains
# responsible for running only on AVX2-capable CPUs.
include(CheckCXXSourceCompiles)
if(MSVC OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(BASE64_AVX2_AVX2_FLAG "/arch:AVX2")
else()
    set(BASE64_AVX2_AVX2_FLAG "-mavx2")
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(BASE64_AVX2_MSVC_FRONTEND ON)
else()
    set(BASE64_AVX2_MSVC_FRONTEND OFF)
endif()
set(CMAKE_REQUIRED_FLAGS "${BASE64_AVX2_AVX2_FLAG}")
check_cxx_source_compiles([=[
#include <immintrin.h>
int main() {
    const __m256i values = _mm256_set1_epi8(42);
    alignas(32) unsigned char bytes[32];
    _mm256_store_si256(reinterpret_cast<__m256i*>(bytes), values);
    return bytes[0] == 42 ? 0 : 1;
}
]=] BASE64_AVX2_COMPILER_SUPPORTS_AVX2)
unset(CMAKE_REQUIRED_FLAGS)
if(NOT BASE64_AVX2_COMPILER_SUPPORTS_AVX2)
    message(FATAL_ERROR
        "base64-avx2 requires a compiler with AVX2 code-generation support "
        "(${BASE64_AVX2_AVX2_FLAG}).")
endif()
message(STATUS "base64-avx2: AVX2 compiler support verified (${BASE64_AVX2_AVX2_FLAG})")

function(base64_avx2_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

function(base64_avx2_configure_interface target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_include_directories(${target} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    base64_avx2_set_warnings(${target})
endfunction()

include(GNUInstallDirs)

add_library(base64_avx2
    src/codec.cpp
    src/avx2.cpp)
add_library(base64_avx2::base64_avx2 ALIAS base64_avx2)
base64_avx2_configure_interface(base64_avx2)

# AVX2 is a hard compile-time requirement. Only the library is built for AVX2;
# consumers of the public header do not need to enable AVX2 for their own code.
target_compile_options(base64_avx2 PRIVATE ${BASE64_AVX2_AVX2_FLAG})

# Exception mode is part of the library/consumer contract. Mixing modes is
# undefined behavior, so the target publishes the matching flags and macro to
# consumers, and the public header rejects mismatches at compile time.
if(BASE64_AVX2_ENABLE_EXCEPTIONS)
    target_compile_definitions(base64_avx2 PUBLIC BASE64_AVX2_NO_EXCEPTIONS=0)
else()
    target_compile_definitions(base64_avx2 PUBLIC BASE64_AVX2_NO_EXCEPTIONS=1)
    if(BASE64_AVX2_MSVC_FRONTEND)
        target_compile_options(base64_avx2 PUBLIC /EHs-c-)
        target_compile_definitions(base64_avx2 PUBLIC _HAS_EXCEPTIONS=0)
    else()
        target_compile_options(base64_avx2 PUBLIC -fno-exceptions)
    endif()
endif()

if(BUILD_SHARED_LIBS)
    target_compile_definitions(base64_avx2
        PUBLIC BASE64_AVX2_SHARED=1
        PRIVATE BASE64_AVX2_BUILDING=1)
endif()
set_target_properties(base64_avx2 PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    POSITION_INDEPENDENT_CODE ON)

if(BASE64_AVX2_BUILD_TESTS)
    enable_testing()
    if(BASE64_AVX2_ENABLE_EXCEPTIONS)
        file(GLOB BASE64_AVX2_TEST_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
        if(BASE64_AVX2_TEST_SOURCES)
            add_executable(base64_avx2_tests ${BASE64_AVX2_TEST_SOURCES})
            base64_avx2_configure_interface(base64_avx2_tests)
            target_include_directories(base64_avx2_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
            target_link_libraries(base64_avx2_tests PRIVATE base64_avx2)
            add_test(NAME base64_avx2_tests COMMAND base64_avx2_tests)
            add_test(NAME base64_avx2_compile_gate
                COMMAND ${CMAKE_COMMAND}
                    "-DCOMPILER=${CMAKE_CXX_COMPILER}"
                    "-DCOMPILER_ID=${CMAKE_CXX_COMPILER_ID}"
                    "-DFRONTEND=${CMAKE_CXX_COMPILER_FRONTEND_VARIANT}"
                    "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/src/avx2.cpp"
                    "-DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/include"
                    "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/compile_gate.cmake")
            set_tests_properties(base64_avx2_compile_gate PROPERTIES TIMEOUT 120)
        endif()
    else()
        add_executable(base64_avx2_no_exceptions_smoke
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/no_exceptions/smoke.cpp")
        base64_avx2_configure_interface(base64_avx2_no_exceptions_smoke)
        target_link_libraries(base64_avx2_no_exceptions_smoke PRIVATE base64_avx2)
        add_test(NAME base64_avx2_no_exceptions_smoke
            COMMAND base64_avx2_no_exceptions_smoke)
    endif()

    if(BASE64_AVX2_ENABLE_EXCEPTIONS)
        set(BASE64_AVX2_LIBRARY_NO_EXCEPTIONS OFF)
    else()
        set(BASE64_AVX2_LIBRARY_NO_EXCEPTIONS ON)
    endif()
    add_test(NAME base64_avx2_exception_mode_gate
        COMMAND ${CMAKE_COMMAND}
            "-DCOMPILER=${CMAKE_CXX_COMPILER}"
            "-DCOMPILER_ID=${CMAKE_CXX_COMPILER_ID}"
            "-DFRONTEND=${CMAKE_CXX_COMPILER_FRONTEND_VARIANT}"
            "-DINCLUDE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/include"
            "-DIMPLICIT_INCLUDE_DIRS=${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DLIBRARY_NO_EXCEPTIONS=${BASE64_AVX2_LIBRARY_NO_EXCEPTIONS}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/exception_mode_gate.cmake")
    set_tests_properties(base64_avx2_exception_mode_gate PROPERTIES TIMEOUT 120)
endif()

if(BASE64_AVX2_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR
            "BASE64_AVX2_BUILD_FUZZERS requires Clang with libFuzzer support "
            "(found ${CMAKE_CXX_COMPILER_ID}).")
    endif()
    if(BASE64_AVX2_BUILD_TESTS)
        message(FATAL_ERROR
            "Set BASE64_AVX2_BUILD_TESTS=OFF when BASE64_AVX2_BUILD_FUZZERS=ON.")
    endif()
    if(NOT BASE64_AVX2_ENABLE_EXCEPTIONS)
        message(FATAL_ERROR
            "The differential fuzz harness requires exceptions; keep "
            "BASE64_AVX2_ENABLE_EXCEPTIONS=ON.")
    endif()
    target_compile_options(base64_avx2 PRIVATE
        -fsanitize=fuzzer-no-link,address,undefined
        -fno-sanitize-recover=all
        -fno-omit-frame-pointer)
    add_executable(base64_avx2_fuzz_decode
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/fuzz_decode.cpp")
    base64_avx2_configure_interface(base64_avx2_fuzz_decode)
    target_include_directories(base64_avx2_fuzz_decode PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(base64_avx2_fuzz_decode PRIVATE base64_avx2)
    target_compile_options(base64_avx2_fuzz_decode PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-sanitize-recover=all
        -fno-omit-frame-pointer)
    target_link_options(base64_avx2_fuzz_decode PRIVATE
        -fsanitize=fuzzer,address,undefined)
endif()

include(CMakePackageConfigHelpers)
install(TARGETS base64_avx2 EXPORT base64_avx2Targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT base64_avx2Targets
    FILE base64_avx2Targets.cmake
    NAMESPACE base64_avx2::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/base64_avx2)
configure_package_config_file(
    cmake/base64_avx2Config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/base64_avx2Config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/base64_avx2)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/base64_avx2ConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/base64_avx2Config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/base64_avx2ConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/base64_avx2)
