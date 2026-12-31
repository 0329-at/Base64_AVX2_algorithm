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

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR
        "base64-avx2 requires an x86-64 target: AVX2 is a compile-time requirement. "
        "The library performs no runtime CPU detection and has no scalar fallback.")
endif()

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
if(MSVC)
    target_compile_options(base64_avx2 PRIVATE /arch:AVX2)
else()
    target_compile_options(base64_avx2 PRIVATE -mavx2)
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
