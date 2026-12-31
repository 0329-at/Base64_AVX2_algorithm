# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

# Verifies that compiling the library sources without AVX2 code generation
# fails with the descriptive preprocessor error. Invoked by CTest so the
# check works with every supported compiler and platform.

foreach(var COMPILER COMPILER_ID SOURCE INCLUDE_DIR WORK_DIR)
    if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "compile_gate.cmake: -D${var}=... is required")
    endif()
endforeach()

set(work "${WORK_DIR}/compile_gate")
file(MAKE_DIRECTORY "${work}")

if(COMPILER_ID STREQUAL "MSVC" OR FRONTEND STREQUAL "MSVC")
    set(command "${COMPILER}" /nologo /std:c++20 "/I${INCLUDE_DIR}" /c "${SOURCE}" "/Fo${work}/noavx2.obj")
else()
    # Some distros (for example Ubuntu GCC 15) default to a target that
    # already defines __AVX2__. Explicitly disable it for the gate so the
    # negative test does not depend on the compiler's default baseline.
    set(command "${COMPILER}" -std=c++20 -mno-avx2 "-I${INCLUDE_DIR}" -c "${SOURCE}" -o "${work}/noavx2.o")
endif()

execute_process(
    COMMAND ${command}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr
    WORKING_DIRECTORY "${WORK_DIR}")

set(log "${stdout}\n${stderr}")
if(result EQUAL 0)
    message(FATAL_ERROR "The library compiled without AVX2 flags; the compile-time AVX2 gate is missing.")
endif()
if(NOT log MATCHES "requires AVX2 code generation")
    message(FATAL_ERROR "Compilation failed for an unexpected reason:\n${log}")
endif()
message(STATUS "compile gate OK: ${COMPILER_ID} rejected the build without AVX2 code generation")
