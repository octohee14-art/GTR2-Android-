cmake_minimum_required(VERSION 3.25)
project(GTR2AndroidCore LANGUAGES C CXX)

file(GLOB_RECURSE GTR2_LIFTED_SOURCES
    "${GTR2_GENERATED_DIR}/gen_*.cpp"
)

if(NOT ANDROID)
    message(FATAL_ERROR "Android NDK required")
endif()

if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "Only arm64-v8a supported")
endif()

set(SWARC_DIR "${CMAKE_CURRENT_LIST_DIR}/../third_party/SwARc"
    CACHE PATH "SwARc source directory")

if(NOT EXISTS "${SWARC_DIR}/cmake/softfloat.cmake")
    message(FATAL_ERROR "SwARc source not found")
endif()

# Load FetchContent BEFORE softfloat.cmake
include(FetchContent)
find_package(Threads REQUIRED)

# Patch upstream FPCR check for Android Bionic
set(PLATFORM_HEADER "${SWARC_DIR}/src/runtime/platform.h")

file(READ "${PLATFORM_HEADER}" PLATFORM_HEADER_CONTENT)

string(REPLACE
    "if (env.__fpcr & 0x01C09F07u) return \"FPCR is not the default\";"
    "uint64_t fpcr = 0;\n    __asm__ volatile(\"mrs %0, fpcr\" : \"=r\"(fpcr));\n    if (fpcr & 0x01C09F07u) return \"FPCR is not the default\";"
    PLATFORM_HEADER_CONTENT
    "${PLATFORM_HEADER_CONTENT}"
)

file(WRITE "${PLATFORM_HEADER}" "${PLATFORM_HEADER_CONTENT}")

include("${SWARC_DIR}/cmake/softfloat.cmake")

add_library(recomp_log STATIC
    "${SWARC_DIR}/src/runtime/log.cpp"
    "${SWARC_DIR}/src/runtime/env.cpp"
)

target_include_directories(recomp_log PUBLIC
    "${SWARC_DIR}/src"
)

target_compile_features(recomp_log PUBLIC cxx_std_20)

set_target_properties(recomp_log PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

add_library(recomp_base STATIC
    "${SWARC_DIR}/src/runtime/guest_memory.cpp"
    "${SWARC_DIR}/src/runtime/guest_alloc.cpp"
    "${SWARC_DIR}/src/runtime/lazy_mem.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/platform_android.cpp"
    "${SWARC_DIR}/src/runtime/pacing.cpp"
    "${SWARC_DIR}/src/runtime/write_watch.cpp"
)

target_include_directories(recomp_base PUBLIC
    "${SWARC_DIR}/src"
)

target_compile_features(recomp_base PUBLIC cxx_std_20)

target_link_libraries(recomp_base PUBLIC
    recomp_log
    Threads::Threads
)

set_target_properties(recomp_base PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

add_library(recomp_x87 STATIC
    "${SWARC_DIR}/src/x86/x87.cpp"
    "${SWARC_DIR}/src/x86/sse.cpp"
    "${SWARC_DIR}/src/x86/sse_ext.cpp"
    "${SWARC_DIR}/src/x86/atomic128.cpp"
)

target_include_directories(recomp_x87 PUBLIC
    "${SWARC_DIR}/src"
)

target_compile_features(recomp_x87 PUBLIC cxx_std_20)

target_compile_options(recomp_x87 PRIVATE
    -O2
    -ffp-contract=off
    -fno-fast-math
)

target_link_libraries(recomp_x87 PUBLIC
    softfloat
    recomp_base
)

set_target_properties(recomp_x87 PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)

set(GTR2_GENERATED_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../generated")

file(GLOB GTR2_LIFTED_SOURCES
    "${GTR2_GENERATED_DIR}/gen_*.cpp")

if(NOT GTR2_LIFTED_SOURCES)
    message(FATAL_ERROR "Lifted GTR2 sources not found")
endif()

add_library(gtr2_lifted STATIC
    ${GTR2_LIFTED_SOURCES}
    "${GTR2_GENERATED_DIR}/table.cpp"
)

target_include_directories(gtr2_lifted PRIVATE
    "${GTR2_GENERATED_DIR}"
    "${SWARC_DIR}/src"
)

target_compile_features(gtr2_lifted PRIVATE cxx_std_20)

target_link_libraries(gtr2_lifted PRIVATE
    recomp_x87
    recomp_base
    recomp_log
    softfloat
)

add_custom_target(gtr2_arm64_core
    DEPENDS
        recomp_log
        recomp_base
        recomp_x87
        gtr2_lifted
)
