cmake_minimum_required(VERSION 3.15)
project(Gameboy
    VERSION 1.0
    DESCRIPTION "Gameboy emulator"
    LANGUAGES C)

find_package(SDL2 REQUIRED CONFIG REQUIRED COMPONENTS SDL2)

add_library(project_warnings INTERFACE)

include(cmake/CompilerWarnings.cmake)
set_project_warnings(project_warnings)

add_library(gb-core)
target_include_directories(gb-core PRIVATE src)
target_link_libraries(gb-core PRIVATE project_warnings)

add_executable(gb-emu)
target_include_directories(gb-emu PRIVATE src)
target_link_libraries(gb-emu PRIVATE project_warnings gb-core SDL2::SDL2)

add_executable(rom-inspector)
target_include_directories(rom-inspector PRIVATE src)

add_subdirectory(src)

enable_testing()
add_subdirectory(tests)
