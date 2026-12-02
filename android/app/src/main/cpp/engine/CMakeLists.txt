# libdeadpool_engine.so - the engine (M1 skeleton, M2 runtime boot test).
#
# Always builds: a small library with a device self-test (page size, 4 GiB address reservation).
#   DEADPOOL_SDK_FULL (set by ../CMakeLists.txt): links the SDK's runtime library (rexruntime, which holds core,
#       filesystem, kernel, UI, audio and input) and adds the runtime boot test.
#   DEADPOOL_SDK_DIR only: builds the SDK's core library (rexcore_sdk.cmake) and links that (M1).
#   neither: stub.

if(DEADPOOL_SDK_FULL)
    add_library(deadpool_engine SHARED engine_jni.cpp engine_boot.cpp)
    set_target_properties(deadpool_engine PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    # Same flags the SDK builds its headers' users with.
    target_compile_options(deadpool_engine PRIVATE -fno-char8_t -ffp-model=strict -fexperimental-library -w)
    target_compile_definitions(deadpool_engine PRIVATE DEADPOOL_HAVE_SDK=1 DEADPOOL_HAVE_RUNTIME=1
                               REXGLUE_BUILD_CONFIG="Release")
    target_link_libraries(deadpool_engine PRIVATE rexruntime log android)
    message(STATUS "deadpool_engine: linking the full SDK runtime from ${DEADPOOL_SDK_DIR}")
else()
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
endif()
