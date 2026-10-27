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
# Override the preset explicitly with `make PRESET=linux-debug`.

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

.PHONY: all debug test run clean fclean re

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
