# Build-time clang-tidy (RUN_CLANG_TIDY=ON): CMake runs clang-tidy on every C++ source it
# compiles, using the same flags. Reads .clang-tidy. A finding fails the build: before 2026-11-15
# findings were warnings, and a warning in a green CI log is one nobody reads.
# Supported by the Ninja and Makefile generators; with MSVC CMake adds --driver-mode=cl itself.
# Third-party code opts out per target (see tests/CMakeLists.txt for catch2).
if(NOT RUN_CLANG_TIDY)
    return()
endif()

find_program(CLANG_TIDY_EXE
    NAMES clang-tidy clang-tidy-22 clang-tidy-21 clang-tidy-20 clang-tidy-19 clang-tidy-18
    HINTS
        "$ENV{VCINSTALLDIR}/Tools/Llvm/x64/bin"             # Visual Studio "C++ Clang Compiler for Windows"
        "$ENV{ProgramFiles}/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin"
        "$ENV{ProgramFiles}/LLVM/bin"                        # LLVM installer / winget
        /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin  # Homebrew llvm
    DOC "clang-tidy executable used when RUN_CLANG_TIDY is ON")

if(NOT CLANG_TIDY_EXE)
    message(WARNING "RUN_CLANG_TIDY=ON but no clang-tidy found; building without it")
    return()
endif()

message(STATUS "clang-tidy: ${CLANG_TIDY_EXE}")
# Applies to every target created after this point; catch2 clears it. The errors are set here
# and not in .clang-tidy, which the editor reads too.
set(CMAKE_CXX_CLANG_TIDY "${CLANG_TIDY_EXE}" "--warnings-as-errors=*")
if(MSVC)
    # With cl, CMake runs clang-tidy in cl driver mode and the /EHsc that CMake itself puts on the
    # compile line does not reach the tidy front end: `try`/`throw` become "exceptions disabled"
    # errors. Passing the flag to clang-tidy directly restores the compiler's actual mode.
    list(APPEND CMAKE_CXX_CLANG_TIDY "--extra-arg=/EHsc")
endif()
