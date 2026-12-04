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

# Benchmark: logs FPS and EE time per frame of a few fixed scenes
add_executable(raylib_ps2_bench benchmark.c)
target_link_libraries(raylib_ps2_bench PRIVATE raylib -ldebug)
set_target_properties(raylib_ps2_bench PROPERTIES SUFFIX ".elf")

# Shaders as screen effects: the same code as on desktop, with resources/shaders/ps2
add_executable(raylib_ps2_effects effects.c)
target_link_libraries(raylib_ps2_effects PRIVATE raylib -ldebug)
set_target_properties(raylib_ps2_effects PROPERTIES SUFFIX ".elf")
add_dependencies(raylib_ps2_effects raylib_ps2)

# examples/core/core_3d_camera_fps.c with a gamepad
add_executable(raylib_ps2_camera_fps camera_fps.c)
target_link_libraries(raylib_ps2_camera_fps PRIVATE raylib -ldebug)
set_target_properties(raylib_ps2_camera_fps PROPERTIES SUFFIX ".elf")

# Files are loaded relative to the ELF location (mass:/..., host:, cdrom0:...)
add_custom_command(TARGET raylib_ps2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/resources $<TARGET_FILE_DIR:raylib_ps2>/resources)
