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
# Override the preset explicitly with `make PRESET=linux-debug`. The three targets below `re`
# need uv (https://docs.astral.sh/uv/).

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
	cmake --preset $(PRESET)
	cmake --build --preset $(PRESET)

debug:
	$(MAKE) CONFIG=debug all

test: all
	ctest --preset $(PRESET) --output-on-failure

run: all
	./$(BIN)

clean:
	cmake --build --preset $(PRESET) --target clean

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
	cmake --preset $(PLATFORM)-debug
	cmake --build --preset $(PLATFORM)-debug
	uv run python -c "import json; print('\n'.join(e['file'] for e in json.load(open('$(TIDY_BUILD)/compile_commands.json')) if 'third_party' not in e['file'] and e['file'].endswith('.cpp')))" \
		| xargs -P 8 -n 4 $(CLANG_TIDY) $(TIDY_FLAGS)
