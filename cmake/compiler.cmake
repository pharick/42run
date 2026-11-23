# Stops the configure when the C++ compiler lacks a C++20 feature the code is written in, with
# one message instead of an error in every file. The one so far: parenthesised aggregate init
# (P0960), `math::Vec3(x, y, z)` on a struct without constructors. GCC 10, Clang 16 and MSVC
# 19.28 have it. Clang 15, which answers to both c++ and g++ on the 42 school's Ubuntu 22.04,
# does not; the Makefile picks the g++-12 installed next to it.
include(CheckCXXSourceCompiles)
check_cxx_source_compiles([[
struct Vec { float x; float y; };
int main() { return Vec(1.0F, 2.0F).y > 1.0F ? 0 : 1; }
]] RUN_HAS_PAREN_AGGREGATE_INIT)

if(NOT RUN_HAS_PAREN_AGGREGATE_INIT)
    message(FATAL_ERROR
        "${CMAKE_CXX_COMPILER} (${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}) lacks "
        "C++20 parenthesised aggregate init (P0960), which needs GCC 10, Clang 16 or MSVC 19.28. "
        "Configure a new build directory with another compiler, e.g. "
        "`rm -rf build && CXX=g++-12 make`")
endif()
