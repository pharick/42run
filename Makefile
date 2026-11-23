# 42run - Makefile wrapper around the CMake presets (the subject asks for a Makefile-like build).
#
#   make            configure + build the release preset for this OS -> build/<preset>/bin/42run
#   make debug      same with the debug preset
#   make test       build + ctest (Catch2 suites)
#   make run        build + run the game
#   make clean      remove the build outputs of the current preset (keeps the configuration)
#   make fclean     remove the whole build/ directory
#   make re         fclean + all
#   make assets     run every asset generator in order (tools/assets.py); lists what changed
#   make lint       what CI's lint job checks: ruff, pyright, clang-format 21, fresh assets
#   make tidy       clang-tidy 21 on every source of the debug build, findings as errors (slow)
#
# Override the preset explicitly with `make PRESET=linux-debug`, the compiler of a new build
# directory with `CXX=g++-12 make`. The three targets below `re` need uv
# (https://docs.astral.sh/uv/).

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

# clang-format and clang-tidy at the version CI's lint job uses, fetched by uv.
CLANG_FORMAT := uvx 'clang-format>=21,<22'
CLANG_TIDY   := uvx --from 'clang-tidy>=21,<22' clang-tidy
TIDY_BUILD   := build/$(PLATFORM)-debug
TIDY_FLAGS   := -p $(TIDY_BUILD) --quiet '--warnings-as-errors=*'
ifeq ($(PLATFORM),macos)
  # The wheel does not know where the SDK is, and its libc++ check of <random> needs INFINITY.
  TIDY_FLAGS += --extra-arg=-isysroot --extra-arg=$(shell xcrun --show-sdk-path) \
                '--extra-arg=-DINFINITY=__builtin_inff()'
endif

.PHONY: all debug test run clean fclean re assets lint tidy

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

assets:
	uv run tools/assets.py

lint:
	uv run ruff format --check tools
	uv run ruff check tools
	uv run pyright
	git ls-files 'src/*.cpp' 'src/*.hpp' 'src/*.mm' 'tests/*.cpp' 'tests/*.hpp' \
		| xargs $(CLANG_FORMAT) --dry-run -Werror
	uv run tools/assets.py --check

# The C++ sources of this platform's debug build, from its compile database: no third-party
# code, and no Objective-C++ (CI lints with the Windows build, which has none).
tidy:
	$(MAKE) PRESET=$(PLATFORM)-debug all
	uv run python -c "import json; print('\n'.join(e['file'] for e in json.load(open('$(TIDY_BUILD)/compile_commands.json')) if 'third_party' not in e['file'] and e['file'].endswith('.cpp')))" \
		| xargs -P 8 -n 4 $(CLANG_TIDY) $(TIDY_FLAGS)
