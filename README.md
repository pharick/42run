# 42run

An endless runner set in 42 Bangkok, written in C++20 on OpenGL 4.1 core. Each OS has its own
hand-written platform layer: Cocoa on macOS, Win32 on Windows, X11/GLX on Linux. No GLFW, SDL,
glad or GLEW: the window, the GL context, input, timing and the GL function loader are all in this
repository.

Status: **M0 complete** (window + 4.1 core context on all three OSes, CI green). Next: M1, the
graphics foundation. The milestones and their "done when" checks are in [PLAN.md](PLAN.md).

## Build

Requirements: CMake ≥ 3.25, Ninja, a C++20 compiler. One configure preset per OS; all of them put
the binaries in `build/<preset>/bin/` with `assets/` copied alongside.

```sh
cmake --preset <preset>            # macos-debug | windows-debug | linux-debug (+ -release variants)
cmake --build --preset <preset>
ctest --preset <preset>            # Catch2 tests
./build/<preset>/bin/42run         # Escape or the close button exits
```

| OS | Toolchain to install | Notes |
| --- | --- | --- |
| macOS | Xcode Command Line Tools, `brew install ninja cmake` | Objective-C++ backend; OpenGL is deprecated by Apple but ships, `GL_SILENCE_DEPRECATION` is set |
| Windows | Visual Studio 2026 Build Tools ("Desktop development with C++"), Ninja, CMake | Run from an **x64** Developer PowerShell (`Launch-VsDevShell.ps1 -Arch amd64`) or open the folder in Visual Studio, which reads the presets. The Windows presets run clang-tidy at build time (`RUN_CLANG_TIDY=ON`) |
| Fedora | `sudo dnf install cmake ninja-build gcc-c++ clang-tools-extra libX11-devel libXext-devel libglvnd-devel mesa-libGL-devel glx-utils xorg-x11-server-Xvfb uv` | Other distributions: the X11 and GL development packages under their local names |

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
src/main.cpp    the only file that sees all three layers
assets/         42 Bangkok kit v0.2 (OBJ meshes, palette, chunk prefabs)
tools/          Python kit generators (uv run ...)
tests/          Catch2 (vendored amalgamation in third_party/catch2)
third_party/    Khronos GL/KHR spec headers, Catch2 (test-only)
docs/progress/  one screenshot per milestone
```

Dependencies point one way: game → engine → platform → OS. `game/` and `engine/` never include an
OS header; `cmake/backend.cmake` picks the backend from the host OS.

## Tooling

- Editor: clangd (VS Code) with `.clangd`, `.clang-format`, `.clang-tidy` at the root. Point clangd
  at your build directory through its user config (`CompileFlags: CompilationDatabase: <repo>/build/<preset>`),
  since the tree may be shared between machines.
- Python tooling: `uv sync` then `uv run tools/kitgen.py`, `uv run ruff check tools`,
  `uv run pyright` (see [tools/README.md](tools/README.md)).
