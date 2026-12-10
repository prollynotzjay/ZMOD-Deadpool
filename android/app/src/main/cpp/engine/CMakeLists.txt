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

    # M3: the recompiled game (tools/android/codegen.sh output), only in local builds on the user's own PC
    # (tools/android/wsl-build-apk.sh). Never in CI: the code is made from the user's default.xex.
    if(DEADPOOL_CODEGEN_DIR)
        set(_gen "${DEADPOOL_CODEGEN_DIR}/generated/default")
        if(NOT EXISTS "${_gen}/sources.cmake" OR NOT EXISTS "${_gen}/deadpool_pch.h")
            message(FATAL_ERROR "DEADPOOL_CODEGEN_DIR '${DEADPOOL_CODEGEN_DIR}' has no generated/default/ "
                                "from tools/android/codegen.sh")
        endif()
        include("${_gen}/sources.cmake")  # GENERATED_SOURCES
        add_library(deadpool_recomp OBJECT ${GENERATED_SOURCES})
        set_target_properties(deadpool_recomp PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
                              POSITION_INDEPENDENT_CODE ON)
        target_include_directories(deadpool_recomp PRIVATE "${_gen}")
        target_link_libraries(deadpool_recomp PRIVATE rexruntime)
        rexglue_apply_target_settings(deadpool_recomp)  # -march, -fno-strict-aliasing, -ffp-model=strict
        # The app is a debug build (-O0 -g), but the game code is always optimised and without debug info: at -O0
        # it would be far too slow, and 300 MB of source with full debug info would not link in 8 GB.
        target_compile_options(deadpool_recomp PRIVATE -fno-char8_t -fexperimental-library -w -O2 -g0)
        target_precompile_headers(deadpool_recomp PRIVATE "${_gen}/deadpool_pch.h")

        # The registration unit is one huge function run once at start-up, and a few units hold very large
        # functions (the codegen log names one of 2.2 MB): -O1 keeps their compile time and memory sane.
        set(DEADPOOL_RECOMP_BIG_BYTES 3000000 CACHE STRING "Generated units above this size compile at -O1")
        set(_big 0)
        foreach(_src ${GENERATED_SOURCES})
            file(SIZE "${_src}" _bytes)
            get_filename_component(_name "${_src}" NAME)
            if(_name STREQUAL "deadpool_register.cpp" OR _bytes GREATER DEADPOOL_RECOMP_BIG_BYTES)
                set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "-O1" SKIP_PRECOMPILE_HEADERS ON)
                math(EXPR _big "${_big} + 1")
            endif()
        endforeach()

        # Each game unit can take a few GB to compile: at most DEADPOOL_RECOMP_JOBS at once.
        set(DEADPOOL_RECOMP_JOBS 3 CACHE STRING "Parallel compiles of generated game code")
        set_property(GLOBAL APPEND PROPERTY JOB_POOLS deadpool_recomp_pool=${DEADPOOL_RECOMP_JOBS})
        set_property(TARGET deadpool_recomp PROPERTY JOB_POOL_COMPILE deadpool_recomp_pool)

        target_link_libraries(deadpool_engine PRIVATE deadpool_recomp)
        target_compile_definitions(deadpool_engine PRIVATE DEADPOOL_HAVE_GAME=1)

        # M4: Play runs the game in a window, with the SDK's Vulkan Xenos GPU (rexgpu-xenos). It is linked here
        # and created directly: the SDK's plugin loader looks next to an executable, which an Android app lacks.
        if(NOT TARGET rexgpu-xenos)
            message(FATAL_ERROR "The SDK did not build rexgpu-xenos (its Vulkan GPU)")
        endif()
        # The ReXApp class is not inside rexruntime: the SDK compiles rex_app.cpp into each app
        # (rexglue_configure_target), without its desktop main(), which engine_play.cpp replaces (SDL_main).
        if(NOT REXGLUE_SHARE_DIR)
            set(REXGLUE_SHARE_DIR "${DEADPOOL_SDK_DIR}/src/ui")
        endif()
        target_sources(deadpool_engine PRIVATE engine_play.cpp "${REXGLUE_SHARE_DIR}/rex_app.cpp")
        target_link_libraries(deadpool_engine PRIVATE rexgpu-xenos)
        # rex_app.cpp includes imgui.h; imgui's code is already inside rexruntime, so only its include path.
        target_include_directories(deadpool_engine PRIVATE
            $<TARGET_PROPERTY:imgui,INTERFACE_INCLUDE_DIRECTORIES>)
        list(LENGTH GENERATED_SOURCES _n)
        message(STATUS "deadpool_engine: game code from ${_gen} (${_n} units, ${_big} at -O1, "
                       "${DEADPOOL_RECOMP_JOBS} at a time)")
    endif()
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
