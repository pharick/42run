cmake_minimum_required(VERSION 3.25)

project(42run
    VERSION 0.0.1
    DESCRIPTION "Endless runner through 42 Bangkok, OpenGL 4.1 core"
    LANGUAGES CXX)

# ---------------------------------------------------------------- options
option(RUN_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(RUN_BUILD_TESTS "Build the ctest suite in tests/" ON)
option(RUN_CLANG_TIDY "Run clang-tidy on every compiled source (cmake/tidy.cmake)" OFF)
set(RUN_PLATFORM "auto" CACHE STRING
    "Platform backend: auto (pick from host OS), cocoa, win32, x11, wayland, stub")
set_property(CACHE RUN_PLATFORM PROPERTY STRINGS auto cocoa win32 x11 wayland stub)

# ---------------------------------------------------------------- global settings
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# Keep every binary in one place so `assets/` sits next to the executable.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# clangd looks for compile_commands.json at the repo root (see .clangd / .vscode/settings.json).
# The link points at the most recently configured build directory. Not on Windows: symlinks
# need Developer Mode there, and the copy fallback runs before the file exists.
if(CMAKE_EXPORT_COMPILE_COMMANDS AND NOT WIN32)
    file(CREATE_LINK ${CMAKE_BINARY_DIR}/compile_commands.json
         ${CMAKE_SOURCE_DIR}/compile_commands.json
         SYMBOLIC)
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(warnings)   # defines project_warnings (INTERFACE)
include(backend)    # defines RUN_BACKEND_* from RUN_PLATFORM + host OS
include(tidy)       # sets CMAKE_CXX_CLANG_TIDY when RUN_CLANG_TIDY is ON

# ---------------------------------------------------------------- third party
# Khronos spec headers only (glcorearb.h & co.). SYSTEM keeps our warnings out of them.
add_library(khronos_headers INTERFACE)
target_include_directories(khronos_headers SYSTEM INTERFACE ${CMAKE_SOURCE_DIR}/third_party)

# ---------------------------------------------------------------- layers
# Dependencies point one way: game -> engine -> platform -> OS (see PLAN.md).
add_subdirectory(src/platform)
add_subdirectory(src/engine)
add_subdirectory(src/game)

# ---------------------------------------------------------------- executable
add_executable(42run src/main.cpp)
target_link_libraries(42run PRIVATE game engine platform project_warnings)

# assets/ next to the binary, so Platform::assetRoot() finds it on every OS.
add_custom_command(TARGET 42run POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:42run>/assets
    COMMENT "Copying assets/ next to 42run")

# ---------------------------------------------------------------- tests
if(RUN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------- summary
message(STATUS "42run: ${CMAKE_BUILD_TYPE} | backend=${RUN_BACKEND} | "
               "compiler=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} | "
               "warnings-as-errors=${RUN_WARNINGS_AS_ERRORS}")
