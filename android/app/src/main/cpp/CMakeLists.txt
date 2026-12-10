cmake_minimum_required(VERSION 3.22)
project(zmod_deadpool_shell CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Three build modes (android/engine/ci/build_apk.sh tries them in this order):
#   full  DEADPOOL_SDK_FULL=ON  the whole ReXGlue SDK (runtime, kernel, filesystem, UI, audio, Vulkan) is built
#                               here, and it also provides SDL3 (shared) for the app. M2.
#   core  DEADPOOL_SDK_DIR      only the SDK's core library, plus the app's own SDL3. M1.
#   stub  neither               device checks only.
if(DEADPOOL_SDK_FULL)
    if(NOT EXISTS "${DEADPOOL_SDK_DIR}/include/rex/platform.h")
        message(FATAL_ERROR "DEADPOOL_SDK_DIR '${DEADPOOL_SDK_DIR}' is not a patched rexglue-sdk-nx tree")
    endif()
    set(REXGLUE_USE_VULKAN ON CACHE BOOL "" FORCE)
    set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "" FORCE)
    set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "" FORCE)
    set(REXGLUE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(REXGLUE_ENABLE_FIDELITYFX OFF CACHE BOOL "" FORCE)
    add_subdirectory("${DEADPOOL_SDK_DIR}" "${CMAKE_BINARY_DIR}/rexsdk")
    # The SDK's thirdparty/sdl3 defines SDL3::SDL3 (shared on Android, see sdk patch 0006).
    if(NOT TARGET SDL3::SDL3)
        message(FATAL_ERROR "The SDK did not define SDL3::SDL3")
    endif()
    # The SDK sets CMAKE_DEBUG_POSTFIX "d", so a debug build named it libSDL3d.so, but SDLActivity loads "SDL3"
    # by name (MainActivity.getLibraries) and failed with "libSDL3.so not found". The other SDK libraries keep
    # their "d": they are only found through DT_NEEDED, never by name.
    if(TARGET SDL3-shared)
        # The SDK also sets CMAKE_RELWITHDEBINFO_POSTFIX "rd": the release game APK got libSDL3rd.so. No suffix in
        # any build type.
        set_target_properties(SDL3-shared PROPERTIES OUTPUT_NAME SDL3 DEBUG_POSTFIX "" RELWITHDEBINFO_POSTFIX ""
                              RELEASE_POSTFIX "" MINSIZEREL_POSTFIX "")
    else()
        message(FATAL_ERROR "The SDK did not define the SDL3-shared target")
    endif()
else()
    if(NOT DEFINED ZMOD_SDL_DIR OR NOT EXISTS "${ZMOD_SDL_DIR}/CMakeLists.txt")
        message(FATAL_ERROR
            "SDL3 source not found at '${ZMOD_SDL_DIR}'. "
            "Clone it to android/third_party/SDL or pass -Psdl3.dir=<path> to Gradle.")
    endif()
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${ZMOD_SDL_DIR}" "${CMAKE_BINARY_DIR}/sdl3")
endif()

# SDLActivity loads "SDL3" and then "main"; main() lives in libmain.so.
add_library(main SHARED main.cpp)
target_link_libraries(main PRIVATE SDL3::SDL3)

# The engine: libdeadpool_engine.so, loaded by the launcher (Engine.java).
add_subdirectory(engine)
