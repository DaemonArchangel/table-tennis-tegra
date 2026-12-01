# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.25)
project(tt_tegra_smoke VERSION 0.1.0 LANGUAGES C CXX)
if(NOT REXGLUE_PLATFORM_SWITCH OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    message(FATAL_ERROR "Use the pinned Mass Effect NX devkitA64 toolchain")
endif()
set(REXSDK_DIR "" CACHE PATH "Pinned Mass Effect NX sdk/ directory")
if(NOT EXISTS "${REXSDK_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Set REXSDK_DIR to the prepared Mass Effect NX sdk/ directory")
endif()
set(REXGLUE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_FIDELITYFX OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "" FORCE)
add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
add_executable(tt-tegra-smoke main.cpp)
set_target_properties(tt-tegra-smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_features(tt-tegra-smoke PRIVATE cxx_std_23)
target_compile_options(tt-tegra-smoke PRIVATE -g1 -ffp-contract=off -fno-strict-aliasing)
rexglue_configure_target(tt-tegra-smoke GPU_PLUGINS xenos)
rexglue_switch_add_nro(tt-tegra-smoke NAME "Table Tennis Tegra Smoke Test" AUTHOR "Table Tennis Tegra contributors" VERSION "0.1.0")

# Test 002 uses the same validated runtime libraries, without changing Test 001.
add_executable(tt-tegra-present present.cpp)
set_target_properties(tt-tegra-present PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_features(tt-tegra-present PRIVATE cxx_std_23)
target_compile_options(tt-tegra-present PRIVATE -g1 -ffp-contract=off -fno-strict-aliasing)
rexglue_configure_target(tt-tegra-present GPU_PLUGINS xenos)
rexglue_switch_add_nro(tt-tegra-present NAME "Table Tennis Tegra Presentation Test" AUTHOR "Table Tennis Tegra contributors" VERSION "0.2.0")

# Test 003: generate and validate original synthetic shaders on the build host.
find_program(TT_GLSLANG glslangValidator REQUIRED NO_CMAKE_FIND_ROOT_PATH)
find_program(TT_SPIRV_VAL spirv-val REQUIRED NO_CMAKE_FIND_ROOT_PATH)
find_program(TT_PYTHON python3 REQUIRED NO_CMAKE_FIND_ROOT_PATH)
set(TT_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/probe-shaders")
file(MAKE_DIRECTORY "${TT_SHADER_DIR}")
foreach(stage IN ITEMS vert frag)
    set(shader "${CMAKE_CURRENT_SOURCE_DIR}/shaders/probe.${stage}")
    set(spv "${TT_SHADER_DIR}/probe_${stage}.spv")
    set(header "${TT_SHADER_DIR}/probe_${stage}.h")
    add_custom_command(OUTPUT "${header}" BYPRODUCTS "${spv}"
        COMMAND "${TT_GLSLANG}" -V --target-env vulkan1.0 -o "${spv}" "${shader}"
        COMMAND "${TT_SPIRV_VAL}" --target-env vulkan1.0 "${spv}"
        COMMAND "${TT_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/embed_spirv.py"
            "${spv}" "${header}" "probe_${stage}"
        DEPENDS "${shader}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/embed_spirv.py"
        VERBATIM)
    list(APPEND TT_SHADER_HEADERS "${header}")
endforeach()
add_executable(tt-tegra-shader shader.cpp ${TT_SHADER_HEADERS})
set_target_properties(tt-tegra-shader PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_include_directories(tt-tegra-shader PRIVATE "${TT_SHADER_DIR}")
target_compile_features(tt-tegra-shader PRIVATE cxx_std_23)
target_compile_options(tt-tegra-shader PRIVATE -g1 -ffp-contract=off -fno-strict-aliasing)
rexglue_configure_target(tt-tegra-shader GPU_PLUGINS xenos)
rexglue_switch_add_nro(tt-tegra-shader NAME "Table Tennis Tegra Shader Test" AUTHOR "Table Tennis Tegra contributors" VERSION "0.3.0")

# Test 004A: no graphics initialization; preserve known static SDK linkage.
add_executable(tt-tegra-ppc ppc.cpp)
set_target_properties(tt-tegra-ppc PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_features(tt-tegra-ppc PRIVATE cxx_std_23)
target_compile_options(tt-tegra-ppc PRIVATE -g1 -ffp-contract=off -fno-strict-aliasing)
rexglue_configure_target(tt-tegra-ppc GPU_PLUGINS xenos)
rexglue_switch_add_nro(tt-tegra-ppc NAME "Table Tennis Tegra PPC ABI Test" AUTHOR "Table Tennis Tegra contributors" VERSION "0.4.0")
