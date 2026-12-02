# raylib PlayStation 2 sample
#
#   cmake -B build -DCMAKE_TOOLCHAIN_FILE=<ps2-kit>/cmake/ps2.toolchain.cmake \
#         [-DPS2GL_ROOT=<ps2-gl install prefix>]
#   cmake --build build
cmake_minimum_required(VERSION 3.16)

project(raylib_ps2 C)

set(PLATFORM "PS2" CACHE STRING "raylib platform" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../.. raylib)

add_executable(raylib_ps2 main.c)
target_link_libraries(raylib_ps2 PRIVATE raylib -ldebug)
set_target_properties(raylib_ps2 PROPERTIES SUFFIX ".elf")
