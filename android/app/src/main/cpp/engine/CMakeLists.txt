# libdeadpool_engine.so - the engine skeleton (milestone M1).
#
# Always builds: a small library with a device self-test (page size, 4 GiB address reservation).
# With -DDEADPOOL_SDK_DIR=<patched rexglue-sdk-nx>, it also builds the SDK's core library for Android and
# links it in, and the self-test adds a fiber switch test. CI passes that automatically
# (see android/engine/ci/).

add_library(deadpool_engine SHARED engine_jni.cpp)
target_compile_features(deadpool_engine PRIVATE cxx_std_20)
target_link_libraries(deadpool_engine PRIVATE log)

if(DEFINED DEADPOOL_SDK_DIR AND NOT "${DEADPOOL_SDK_DIR}" STREQUAL "")
    if(NOT EXISTS "${DEADPOOL_SDK_DIR}/include/rex/platform.h")
        message(FATAL_ERROR "DEADPOOL_SDK_DIR '${DEADPOOL_SDK_DIR}' is not a rexglue-sdk-nx tree")
    endif()
    include("${CMAKE_CURRENT_LIST_DIR}/rexcore_sdk.cmake")
    target_link_libraries(deadpool_engine PRIVATE rexcore_sdk)
    target_compile_definitions(deadpool_engine PRIVATE DEADPOOL_HAVE_SDK=1)
    message(STATUS "deadpool_engine: linking the SDK core library from ${DEADPOOL_SDK_DIR}")
else()
    message(STATUS "deadpool_engine: no SDK (stub engine)")
endif()
