# Builds the ReXGlue SDK's core library (rexcore) as a static library, without the SDK's own top-level
# CMake (that one configures Vulkan, SDL, FFmpeg, ... which M1 does not need).
#
# Inputs:   DEADPOOL_SDK_DIR           the patched rexglue-sdk-nx tree
#           DEADPOOL_SDK_HOST_CHECK    ON: build the generic Linux sources (used to check this file on a PC)
# Output:   target rexcore_sdk
#
# The source list mirrors src/core/CMakeLists.txt of the SDK (UNIX branch), minus the Xenos data-format
# sources and perf counters, which nothing in M1 uses.

set(_sdk "${DEADPOOL_SDK_DIR}")
set(_tp "${_sdk}/thirdparty")

foreach(_m fmt spdlog xxHash utfcpp tomlplusplus simde cli11)
    file(GLOB _files "${_tp}/${_m}/*")
    if(NOT _files)
        message(FATAL_ERROR "SDK third-party source '${_m}' is missing in ${_tp}")
    endif()
endforeach()

# ---- third-party (same settings as the SDK's thirdparty/CMakeLists.txt)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(FMT_DOC OFF CACHE BOOL "" FORCE)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${_tp}/fmt" "${CMAKE_CURRENT_BINARY_DIR}/fmt" EXCLUDE_FROM_ALL)

set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${_tp}/spdlog" "${CMAKE_CURRENT_BINARY_DIR}/spdlog" EXCLUDE_FROM_ALL)

set(XXHASH_BUILD_XXHSUM OFF CACHE BOOL "" FORCE)
add_subdirectory("${_tp}/xxHash/cmake_unofficial" "${CMAKE_CURRENT_BINARY_DIR}/xxhash" EXCLUDE_FROM_ALL)

add_subdirectory("${_tp}/utfcpp" "${CMAKE_CURRENT_BINARY_DIR}/utfcpp" EXCLUDE_FROM_ALL)

add_library(rexsdk_tomlplusplus INTERFACE)
target_include_directories(rexsdk_tomlplusplus SYSTEM INTERFACE "${_tp}/tomlplusplus/include")

add_library(rexsdk_simde INTERFACE)
target_include_directories(rexsdk_simde INTERFACE "${_tp}/simde" "${_tp}/simde/simde")

add_library(rexsdk_disruptorplus INTERFACE)
target_include_directories(rexsdk_disruptorplus INTERFACE "${_tp}/disruptorplus/include")

# ---- generated version header (SDK's include/rex/version.h.in)
set(REXGLUE_DERIVED_MAJOR 0)
set(REXGLUE_DERIVED_MINOR 10)
set(REXGLUE_DERIVED_PATCH 0)
set(REXGLUE_DERIVED_TWEAK 0)
set(REXGLUE_FULL_VERSION "0.10.0-android-m1")
set(REXGLUE_NUMERIC_VERSION "0.10.0")
set(REXGLUE_FLOOR_VERSION "0.10.0")
set(REXGLUE_VERSION_CHANNEL "dev")
set(REX_PLATFORM "android-arm64")
set(REXGLUE_BUILD_TIMESTAMP "00000000_0000")
set(_gen "${CMAKE_CURRENT_BINARY_DIR}/rexsdk_generated")
configure_file("${_sdk}/include/rex/version.h.in" "${_gen}/include/rex/version.h" @ONLY)

# ---- sources
set(_core "${_sdk}/src/core")
set(_common
    arena.cpp bit_map.cpp bit_stream.cpp byte_stream.cpp clock.cpp cvar.cpp exception_handler.cpp
    filesystem.cpp filesystem_wildcard.cpp hash.cpp logging.cpp memory.cpp mutex.cpp ring_buffer.cpp
    string_buffer.cpp threading.cpp timer_queue.cpp utf8.cpp vec128.cpp)
set(_posix
    atomic_posix.cpp clock_posix.cpp dbg_posix.cpp dynlib_posix.cpp exception_handler_posix.cpp
    filesystem_posix.cpp mapped_memory_posix.cpp math_gcc.cpp memory_posix.cpp
    platform/console_posix.cpp platform/env_posix.cpp seh_posix.cpp socket_posix.cpp system_posix.cpp
    threading_posix.cpp)
if(DEADPOOL_SDK_HOST_CHECK)
    list(APPEND _posix fiber_posix.cpp)
else()
    # Android: no makecontext/swapcontext, so the hand-written aarch64 fiber backend; plus the Android shim.
    list(APPEND _posix fiber_switch.cpp android_support.cpp)
endif()

set(_srcs)
foreach(_f ${_common} ${_posix})
    list(APPEND _srcs "${_core}/${_f}")
endforeach()

add_library(rexcore_sdk STATIC ${_srcs})
set_target_properties(rexcore_sdk PROPERTIES
    CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

target_include_directories(rexcore_sdk PUBLIC
    "${_sdk}/include"
    "${_gen}/include")
target_include_directories(rexcore_sdk PRIVATE
    "${_sdk}"
    "${_tp}/cli11/include")

target_compile_definitions(rexcore_sdk PUBLIC REXGLUE_BUILD_CONFIG="Release")
target_compile_options(rexcore_sdk PRIVATE
    -fno-strict-aliasing -ffp-model=strict -fno-char8_t -w)

# libc++ 18 (NDK r27) keeps std::jthread behind this flag; harmless on newer libc++.
set_source_files_properties("${_core}/timer_queue.cpp" PROPERTIES COMPILE_OPTIONS "-fexperimental-library")

target_link_libraries(rexcore_sdk
    PUBLIC fmt::fmt spdlog::spdlog rexsdk_simde rexsdk_tomlplusplus
    PRIVATE rexsdk_disruptorplus utf8cpp xxHash::xxhash)
if(ANDROID)
    target_link_libraries(rexcore_sdk PUBLIC dl log)
else()
    target_link_libraries(rexcore_sdk PUBLIC pthread rt dl)
endif()
