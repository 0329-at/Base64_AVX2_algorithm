# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Rights-Reserved: TDM reserved under EU 2019/790 Art. 4(3), subject to LICENSE

# Verifies the public header's exception-mode guard. A probe compiled with the
# mode declared by the library must succeed; probes with mismatched compiler
# flags and BASE64_AVX2_NO_EXCEPTIONS definitions must fail with the intended
# diagnostic. Invoked by CTest so the check works with every supported compiler.

foreach(var COMPILER COMPILER_ID INCLUDE_DIR WORK_DIR)
    if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
        message(FATAL_ERROR "exception_mode_gate.cmake: -D${var}=... is required")
    endif()
endforeach()
if(NOT DEFINED LIBRARY_NO_EXCEPTIONS)
    message(FATAL_ERROR "exception_mode_gate.cmake: -DLIBRARY_NO_EXCEPTIONS=ON|OFF is required")
endif()

set(work "${WORK_DIR}/exception_mode_gate")
file(MAKE_DIRECTORY "${work}")
set(source "${work}/probe.cpp")
file(WRITE "${source}" "#include <base64_avx2.hpp>\nint main() { return 0; }\n")

if(COMPILER_ID STREQUAL "MSVC" OR FRONTEND STREQUAL "MSVC")
    set(msvc TRUE)
    set(flag_enabled /EHsc)
    set(flag_disabled /EHs-c-)
    set(def_one /DBASE64_AVX2_NO_EXCEPTIONS=1)
    set(def_zero /DBASE64_AVX2_NO_EXCEPTIONS=0)
    set(def_two /DBASE64_AVX2_NO_EXCEPTIONS=2)
else()
    set(msvc FALSE)
    set(flag_enabled -fexceptions)
    set(flag_disabled -fno-exceptions)
    set(def_one -DBASE64_AVX2_NO_EXCEPTIONS=1)
    set(def_zero -DBASE64_AVX2_NO_EXCEPTIONS=0)
    set(def_two -DBASE64_AVX2_NO_EXCEPTIONS=2)
endif()

# A direct cl.exe invocation outside a developer command prompt does not see
# the standard-library include directories through INCLUDE. CMake already knows
# the compiler's implicit include paths, so pass them explicitly for MSVC.
set(msvc_include_flags)
if(msvc AND DEFINED IMPLICIT_INCLUDE_DIRS)
    foreach(dir IN LISTS IMPLICIT_INCLUDE_DIRS)
        if(NOT "${dir}" STREQUAL "")
            list(APPEND msvc_include_flags "/I${dir}")
        endif()
    endforeach()
endif()

function(run_probe name expect_success expected_pattern)
    if(msvc)
        set(command "${COMPILER}" /nologo /std:c++20 "/I${INCLUDE_DIR}" /c "${source}"
            ${msvc_include_flags} "/Fo${work}/${name}.obj" ${ARGN})
    else()
        set(command "${COMPILER}" -std=c++20 "-I${INCLUDE_DIR}" -c "${source}"
            -o "${work}/${name}.o" ${ARGN})
    endif()
    execute_process(
        COMMAND ${command}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr
        WORKING_DIRECTORY "${WORK_DIR}")
    set(log "${stdout}\n${stderr}")
    if(expect_success)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "exception mode gate: valid probe '${name}' failed:\n${log}")
        endif()
        message(STATUS "exception mode gate: valid probe '${name}' compiled")
    else()
        if(result EQUAL 0)
            message(FATAL_ERROR "exception mode gate: mismatched probe '${name}' compiled successfully")
        endif()
        if(NOT log MATCHES "${expected_pattern}")
            message(FATAL_ERROR
                "exception mode gate: probe '${name}' failed for an unexpected reason:\n${log}")
        endif()
        message(STATUS "exception mode gate: mismatch '${name}' rejected")
    endif()
endfunction()

if(LIBRARY_NO_EXCEPTIONS)
    run_probe(valid TRUE "" ${flag_disabled} ${def_one})
else()
    run_probe(valid TRUE "" ${flag_enabled} ${def_zero})
endif()
run_probe(enabled_with_no_exception_macro FALSE "conflicts with enabled"
    ${flag_enabled} ${def_one})
run_probe(disabled_with_zero_macro FALSE "is required when C"
    ${flag_disabled} ${def_zero})
run_probe(disabled_without_macro FALSE "is required when C" ${flag_disabled})
run_probe(invalid_macro_value FALSE "must be 0 or 1" ${flag_enabled} ${def_two})
