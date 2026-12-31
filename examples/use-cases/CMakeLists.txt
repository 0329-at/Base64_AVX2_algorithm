# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

cmake_minimum_required(VERSION 3.20)
project(base64_avx2_use_cases LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(base64_avx2 2.0 CONFIG REQUIRED)

add_executable(base64_avx2_use_cases main.cpp)
target_link_libraries(base64_avx2_use_cases PRIVATE base64_avx2::base64_avx2)
