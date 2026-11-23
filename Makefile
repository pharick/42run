# 42run - Makefile wrapper around the CMake presets (the subject asks for a Makefile-like build).
#
#   make            configure + build the release preset for this OS -> build/<preset>/bin/42run
#   make debug      same with the debug preset
#   make test       build + ctest (Catch2 suites)
#   make run        build + run the game
#   make clean      remove the build outputs of the current preset (keeps the configuration)
#   make fclean     remove the whole build/ directory
#   make re         fclean + all
#
# Override the preset explicitly with `make PRESET=linux-debug`, the compiler of a new build
# directory with `CXX=g++-12 make`.

UNAME_S := $(shell uname -s 2>/dev/null)
ifeq ($(OS),Windows_NT)
  PLATFORM := windows
else ifeq ($(UNAME_S),Darwin)
  PLATFORM := macos
else
  PLATFORM := linux
endif

CONFIG ?= release
PRESET ?= $(PLATFORM)-$(CONFIG)
BIN    := build/$(PRESET)/bin/42run
CACHE  := build/$(PRESET)/CMakeCache.txt

CONFIGURE := cmake --preset $(PRESET)
BUILD     := cmake --build --preset $(PRESET)

# The presets name Ninja. Where it is missing (the 42 school's Ubuntu 22.04 has none) a new build
# directory gets Make instead; a configured one keeps what its cache names, as CMake refuses a
# second generator in the same directory.
ifneq ($(PLATFORM),windows)
  ifneq ($(wildcard $(CACHE)),)
    GENERATOR := $(shell sed -n 's/^CMAKE_GENERATOR:INTERNAL=//p' $(CACHE))
  else ifeq ($(shell command -v ninja),)
    GENERATOR := Unix Makefiles
  endif
  ifeq ($(GENERATOR),Unix Makefiles)
    CONFIGURE += -G "Unix Makefiles"
    BUILD     += --parallel $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
  endif
endif

# On Linux a new build directory takes the first of these compilers that has C++20 parenthesised
# aggregate init, unless CXX is set: on the school's Ubuntu c++ and g++ are both Clang 15, which
# lacks it, and g++-12 sits next to them. cmake/compiler.cmake explains a failure.
LINUX_CXX := c++ g++ g++-15 g++-14 g++-13 g++-12 g++-11 g++-10 \
             clang++-21 clang++-20 clang++-19 clang++-18 clang++-17 clang++-16
PAREN_INIT := struct V { int x; int y; }; int main() { return V(1, 2).y - 2; }
ifeq ($(PLATFORM)-$(origin CXX),linux-default)
  ifeq ($(wildcard $(CACHE)),)
    PICKED_CXX := $(shell for c in $(LINUX_CXX); do \
        echo '$(PAREN_INIT)' | $$c -std=c++20 -fsyntax-only -x c++ - 2>/dev/null && { echo $$c; break; }; \
      done)
    ifneq ($(PICKED_CXX),)
      export CXX := $(PICKED_CXX)
    endif
  endif
endif

.PHONY: all debug test run clean fclean re

all:
	$(CONFIGURE)
	$(BUILD)

debug:
	$(MAKE) CONFIG=debug all

test: all
	ctest --preset $(PRESET) --output-on-failure

run: all
	./$(BIN)

clean:
	$(BUILD) --target clean

fclean:
	rm -rf build

re: fclean all

