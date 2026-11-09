cmake_minimum_required(VERSION 3.26)

project(42run
    VERSION 0.2.0
    DESCRIPTION "Endless runner through 42 Bangkok, OpenGL 4.1 core"
    LANGUAGES CXX)

# ---------------------------------------------------------------- options
option(RUN_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(RUN_BUILD_TESTS "Build the ctest suite in tests/" ON)
option(RUN_BUILD_TOOLS "Build the C++ dev tools in tools/ (trackdump)" ON)
option(RUN_CLANG_TIDY "Run clang-tidy on every compiled source (cmake/tidy.cmake)" OFF)
set(RUN_PLATFORM "auto" CACHE STRING
    "Platform backend: auto (pick from host OS), cocoa, win32, x11, stub")
set_property(CACHE RUN_PLATFORM PROPERTY STRINGS auto cocoa win32 x11 stub)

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

# compile_commands.json is written into each build directory. clangd is pointed at the right one
# per machine through its user config (CompileFlags: CompilationDatabase), not a symlink here:
# the source tree is shared between macOS and the Linux/Windows VMs, and a single link at the
# root can only be right for one of them.

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(warnings)   # defines project_warnings (INTERFACE)
include(backend)    # defines RUN_BACKEND_* from RUN_PLATFORM + host OS
include(tidy)       # sets CMAKE_CXX_CLANG_TIDY when RUN_CLANG_TIDY is ON

# ---------------------------------------------------------------- third party
# Khronos spec headers only (glcorearb.h & co.). SYSTEM keeps our warnings out of them.
add_library(khronos_headers INTERFACE)
target_include_directories(khronos_headers SYSTEM INTERFACE ${CMAKE_SOURCE_DIR}/third_party)
# On Windows glcorearb.h includes <windows.h> for APIENTRY, so every TU that sees the GL
# headers (engine, tests, main.cpp) also sees its min/max macros unless NOMINMAX is set.
# Catch2 and <algorithm> break on them. Attached here so the definition follows the include.
target_compile_definitions(khronos_headers INTERFACE
    $<$<PLATFORM_ID:Windows>:NOMINMAX;WIN32_LEAN_AND_MEAN>)

# ---------------------------------------------------------------- layers
# Dependencies point one way: game -> engine -> platform -> OS (see PLAN.md); app -> engine holds
# the executable's own helpers (options, stats line) so tests reach them without a window.
add_subdirectory(src/platform)
add_subdirectory(src/engine)
add_subdirectory(src/game)
add_subdirectory(src/app)

# ---------------------------------------------------------------- executable
add_executable(42run src/main.cpp)
target_link_libraries(42run PRIVATE app game engine platform project_warnings)

# Development path: Debug builds read assets/ straight from the source tree when it exists, so
# shader hot reload (M1.3) sees edits without a rebuild. Release builds and the tests use the
# exe-relative copy below, which is also what ships.
target_compile_definitions(42run PRIVATE
    $<$<CONFIG:Debug>:RUN_DEV_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets">)

# assets/ next to the binary, so Platform::assetRoot() finds it on every OS. A target of its own
# (not a POST_BUILD step) so an asset-only edit still refreshes the copy that the tests and
# Release builds read; copy_directory_if_different leaves untouched files alone, so the
# Release game's shader mtime watch does not fire on every build.
add_custom_target(run_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:42run>/assets
    COMMENT "Copying assets/ next to 42run"
    VERBATIM)
add_dependencies(42run run_assets)

# ---------------------------------------------------------------- tests
if(RUN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------- dev tools
# After the tests block: trackdump registers a smoke test, which needs enable_testing() first.
if(RUN_BUILD_TOOLS)
    add_subdirectory(tools/trackdump)
endif()

# ---------------------------------------------------------------- summary
message(STATUS "42run: ${CMAKE_BUILD_TYPE} | backend=${RUN_BACKEND} | "
               "compiler=${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION} | "
               "warnings-as-errors=${RUN_WARNINGS_AS_ERRORS}")
