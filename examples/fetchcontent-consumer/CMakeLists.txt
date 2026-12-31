# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

cmake_minimum_required(VERSION 3.20)
project(base64_avx2_fetchcontent_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    base64_avx2
    GIT_REPOSITORY https://github.com/0329-at/Base64_AVX2_algorithm.git
    GIT_TAG main # pin a release tag or commit in production
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(base64_avx2)

add_executable(base64_avx2_fetchcontent_consumer main.cpp)
target_link_libraries(base64_avx2_fetchcontent_consumer PRIVATE base64_avx2::base64_avx2)
