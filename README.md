# 42run

An endless runner set in 42 Bangkok, written in C++20 on OpenGL 4.1 core. Each OS has its own
hand-written platform layer: Cocoa on macOS, Win32 on Windows, X11/GLX on Linux. No GLFW, SDL,
glad or GLEW: the window, the GL context, input, timing and the GL function loader are all in this
repository.

Status: **M3 is in, M4 is under way.** The game plays on the 42 Bangkok kit: twelve chunk prefabs,
a jointed runner with a kitten beside her, coins, obstacle patterns read from a tuning file, lamps
and screens that light the rooms. M4 so far: distance fog, a fixed 120 Hz step, origin rebasing,
daylight per room, a gradient sky with a day cycle, transparent glass, a post-process pass with
an outline and a color grade, a fall when a run ends, and the menu, pause and game-over screens
as panels in a distance-field font, with a best distance. Mint, the narrator, speaks from a
portrait and a speech bubble; coins lie in lines that rise over the obstacles; a jump that
comes down on an obstacle is a stumble, not a crash; a change of screen slides in; and on the
menu she waits facing the camera, the kitten at her feet. The Bangkok skyline stands on the
horizon, coloured by the hour, with lit windows at night. Still open: packaging. The last tag
is `v0.2-mandatory`: every mandatory element of the subject, on colored cubes.
The milestones and their "done when" checks are in [PLAN.md](PLAN.md), with the subject
checklist and the feature behind each line as its appendix; how each finished step was really
built is in [docs/HISTORY.md](docs/HISTORY.md).

## Play

| Key | Action |
| --- | --- |
| Left / Right | change lane (one lane per press, also mid-air) |
| Space | jump (1.25 m, about 0.6 s; clears anything up to 1.05 m) |
| Space | on a screen: start from the menu, resume from pause, retry after a game over (the next run uses `seed + 1`) |
| Escape | pause the run, and resume it from the pause; also leaves inspect |
| Q | quit, from the menu, a pause or a game over |
| F1 | inspect: pause and orbit the slot under the player; F1 again resumes |
| in inspect: drag / arrows, wheel | orbit the slot, zoom |
| in inspect: Enter, Space | next slot along the ring, collider wireframes on or off |

Speed ramps from 8 to 16 m/s over the first 600 m. Obstacles are spawned at run time in patterns
that always leave a lane open, none in the first 30 m and more of them as you go;
the meter in the top-right counts metres. The best distance of a finished run is kept in
`best.txt` next to the executable and shown on the menu and the game-over screen. Every run prints `game: seed N`; `42run --seed N` replays
it exactly, `--frames N` exits after N frames (used by the CI smoke test), `--help` lists the flags.
Every number that shapes a run, and the obstacle patterns themselves, live in `assets/tuning.txt`;
the game reloads it on every save, and `--tuning FILE` points it at another file.

## Build

Requirements: CMake ≥ 3.22, a C++20 compiler with parenthesised aggregate init (GCC 10, Clang 16,
MSVC 19.28 or newer), Ninja, and `make` for the wrapper. Without Ninja the wrapper configures Make
instead; on Linux it also skips a default `c++` that is too old for the first compiler that is not
(`CXX=...` overrides). One configure preset per OS; all of them put the binaries in
`build/<preset>/bin/` with `assets/` copied alongside.

```sh
make                               # = cmake --preset <os>-release && cmake --build --preset <os>-release
make test                          # + ctest: the Catch2 suites (one per milestone step, tests/)
make run                           # build + run build/<os>-release/bin/42run
make debug                         # the debug preset: shader hot reload reads assets/ from the source tree
make assets                        # regenerate every generated asset (needs uv, see tools/README.md)
make lint                          # what CI's lint job checks: ruff, pyright, clang-format 21, fresh assets
make tidy                          # clang-tidy 21 over the debug build, findings as errors (a few minutes)
```

or the presets directly:

```sh
cmake --preset <preset>            # macos-debug | windows-debug | linux-debug (+ -release variants)
cmake --build --preset <preset>
ctest --preset <preset>            # Catch2 tests
./build/<preset>/bin/42run         # Q on any screen, or the close button, exits
```

| OS | Toolchain to install | Notes |
| --- | --- | --- |
| macOS | Xcode Command Line Tools, `brew install ninja cmake` | Objective-C++ backend; OpenGL is deprecated by Apple but ships, `GL_SILENCE_DEPRECATION` is set |
| Windows | Visual Studio 2026 Build Tools ("Desktop development with C++"), Ninja, CMake | Run from an **x64** Developer PowerShell (`Launch-VsDevShell.ps1 -Arch amd64`) or open the folder in Visual Studio, which reads the presets. The Windows presets run clang-tidy at build time (`RUN_CLANG_TIDY=ON`) |
| Fedora | `sudo dnf install cmake ninja-build gcc-c++ clang-tools-extra libX11-devel libXext-devel libglvnd-devel mesa-libGL-devel glx-utils xorg-x11-server-Xvfb uv` | Other distributions: the X11 and GL development packages under their local names |
| Ubuntu 22.04, the 42 school's computers | nothing | CMake 3.22, Make, `g++-12` and the X11 and GL headers are installed. `c++` and `g++` are Clang 15, too old, so `make` takes `g++-12`; there is no Ninja, so it configures Make |

Useful CMake options: `-DRUN_CLANG_TIDY=ON` (clang-tidy on every compiled source, reads
`.clang-tidy`), `-DRUN_WARNINGS_AS_ERRORS=OFF`, `-DRUN_PLATFORM=stub|cocoa|win32|x11`.

## Tested with (M0.10, 2026-10-18)

| OS | Hardware / driver | Compiler | GL context obtained |
| --- | --- | --- | --- |
| macOS 27.0.1 (arm64) | Apple Silicon | Apple clang 21.0.0, CMake 4.4.4, Ninja 1.13.2 | `4.1 Metal - 91.7`, 2560×1440 for a 1280×720 window (Retina) |
| Windows 11 (10.0.26300, x64) | Parallels VM, Parallels display driver | MSVC 19.51 (Visual Studio 2026 Community) | `4.1 - Build 27.0.3`, 2560×1440 at 200 % scaling (per-monitor DPI v2) |
| Fedora 44 (aarch64, kernel 7.2.11) | Parallels VM, virgl (Mesa 26.2.4) | GCC 16.2.1 | virgl offers 4.0 core only; with `LIBGL_ALWAYS_SOFTWARE=1` (llvmpipe): `4.6 (Core Profile) Mesa 26.2.4`, 1280×720. GNOME/Wayland session via XWayland |

CI (GitHub Actions, [ci.yml](.github/workflows/ci.yml)) builds and tests every push on
`ubuntu-latest` (GCC), `windows-latest` (MSVC) and `macos-latest` (AppleClang), and lints the
Python tooling (ruff, pyright) and the C++ formatting (clang-format ≥ 21).

## Layout

```
src/platform/   platform.hpp + one backend per OS (cocoa/, win32/, x11/, stub/), fs/ asset root
src/engine/     portable rendering + math (OpenGL 4.1 core only, no OS calls)
src/game/       the runner: pure logic + draw submission
src/app/        the executable's own logic: command line, stats line, best.txt (sees engine only)
src/main.cpp    the only file that sees every layer
assets/         the 42 Bangkok kit (OBJ meshes, palette, chunk prefabs), shaders, the interface font, tuning.txt
tools/          Python kit generators (uv run ...)
tests/          Catch2 (vendored amalgamation in third_party/catch2)
third_party/    Khronos GL/KHR spec headers, Catch2 (test-only)
docs/           HISTORY.md (as-built notes) and concept images: the kit's board, the screens' mockups, Mint's portraits
```

Dependencies point one way: game → engine → platform → OS. `game/` and `engine/` never include an
OS header; `cmake/backend.cmake` picks the backend from the host OS.

## Tooling

- Editor: clangd (VS Code) with `.clangd`, `.clang-format`, `.clang-tidy` at the root. Point clangd
  at your build directory through its user config (`CompileFlags: CompilationDatabase: <repo>/build/<preset>`),
  since the tree may be shared between machines.
- Python tooling: `uv sync` then `uv run tools/json2kit.py --check`,
  `uv run tools/json2chunk.py --check`, `uv run ruff check tools`, `uv run pyright` (see
  [tools/README.md](tools/README.md) for the generators).
