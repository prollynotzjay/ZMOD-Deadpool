cmake_minimum_required(VERSION 3.22)
project(zmod_deadpool_shell CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED ZMOD_SDL_DIR OR NOT EXISTS "${ZMOD_SDL_DIR}/CMakeLists.txt")
    message(FATAL_ERROR
        "SDL3 source not found at '${ZMOD_SDL_DIR}'. "
        "Clone it to android/third_party/SDL or pass -Psdl3.dir=<path> to Gradle.")
endif()

set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${ZMOD_SDL_DIR}" "${CMAKE_BINARY_DIR}/sdl3")

# SDLActivity loads "SDL3" and then "main"; main() lives in libmain.so.
add_library(main SHARED main.cpp)
target_link_libraries(main PRIVATE SDL3::SDL3)

# The engine skeleton: libdeadpool_engine.so, loaded by the launcher (Engine.java).
add_subdirectory(engine)
