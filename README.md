# 42run

An endless runner through the 42 Bangkok campus, written in C++20 on OpenGL 4.1 core. There is
no window or GL library: the window, the GL context, input and the GL function loader are written
here for each OS (Cocoa on macOS, X11/GLX on Linux, Win32 on Windows), along with the matrices,
the OBJ and BMP loaders, the shaders and the gameplay.

## Build and run

On the school computers (Ubuntu 22.04) there is nothing to install:

```sh
make        # builds build/linux-release/bin/42run, with assets/ copied next to it
make run    # builds, then starts the game
```

The default `c++` there is Clang 15, too old for the C++20 the code is written in, so `make`
picks the installed `g++-12`, and uses Make since there is no Ninja.

| OS | Install | Then |
| --- | --- | --- |
| macOS | Xcode Command Line Tools, CMake (`brew install cmake`) | `make run` |
| Other Linux | CMake ≥ 3.22, GCC ≥ 10 or Clang ≥ 16, the X11 and OpenGL development headers (Ubuntu: `libx11-dev libxext-dev libgl1-mesa-dev`) | `make run` |
| Windows | Visual Studio Build Tools (Desktop development with C++), CMake, Ninja | In an x64 Developer PowerShell: `cmake --preset windows-release`, `cmake --build --preset windows-release`, then `build\windows-release\bin\42run.exe` |

Other targets: `make test` builds and runs the 56 test suites, `make clean`, `make fclean` and
`make re` do what they say.

If the game exits with `x11: failed to create a GLX 4.1 core context`, the machine's GL driver
lacks 4.1 core; `LIBGL_ALWAYS_SOFTWARE=1 make run` uses Mesa's software renderer instead.

## How to play

| Key | Action |
| --- | --- |
| Left / Right | change lane (one lane per press, also mid-air) |
| Space | jump; on a screen: start, resume, or retry after a game over |
| Escape | pause, and resume |
| Q | quit, from the menu, the pause or the game over screen |
| F1 | inspect: pause and orbit the scene around the player (drag or arrows, wheel to zoom); F1 again resumes |

The run speeds up from 8 to 16 m/s over the first 600 m. Obstacles come in patterns that always
leave a lane open: low ones to jump, walls to dodge. Landing on top of one is a stumble that slows
the run; running into one ends it. The meter in the top-right corner counts the metres and the
coins; the best distance is kept in `best.txt` next to the executable.

Every run prints its seed. `42run --seed N` replays a run exactly, `--ghost` turns collisions
off to look around, and `--help` lists every flag.

## The subject, point by point

| Mandatory element | Where |
| --- | --- |
| A set with a cool perspective | chase camera behind the runner, `math::perspective` (`src/engine/math/transform.hpp`) |
| A set that moves forward | the runner advances at the current speed; chunks are recycled ahead (`src/game/world/track.cpp`) |
| A random set from a limited number of 3D elements and obstacles | a seeded generator glues twelve chunk prefabs built from the 91 kit meshes, and spawns obstacles in patterns (`src/game/world/generator.cpp`, `src/game/play/obstacles.cpp`, `assets/chunks/`) |
| Inspired by the architecture of the campus | the 42 Bangkok kit, modelled after the campus: entrance, desk areas, open space, the Thai area, the sky walk, stairs, the food arcade, the parking, the gate lobby |
| A character that moves laterally and jumps | `src/game/play/player.cpp`, drawn as a jointed runner (`src/game/rig/runner.cpp`) |
| Obstacles to avoid or jump over, otherwise the game stops | box tests of the player against the obstacles (`src/game/play/obstacles.cpp`), then the game over screen |
| A distance meter | the plate in the top-right corner (`src/game/view/screens.cpp`) |

| Technical constraint | How |
| --- | --- |
| Binary `42run`, built by a Makefile-like mechanism | `Makefile` over CMake presets |
| OpenGL ≥ 4.0 with shaders | 4.1 core on every OS, `#version 410 core`, four shader programs in `assets/shaders/` |
| Meshes created or loaded by own code | own OBJ parser (`src/engine/data/obj.cpp`), generated cube, quad and full-screen triangle (`src/engine/data/primitives.cpp`) |
| OpenGL used directly | own function loader (`src/engine/gl/`); every GL call goes through it, no glad or GLEW |
| Own transformation matrices | `src/engine/math/` (`Mat4`, translate, rotate, scale, perspective, orthographic, lookAt, inverse) |
| Windowing library only, no gameplay library | no library at all: native windowing in `src/platform/` (`cocoa/`, `x11/`, `win32/`); the gameplay is all in `src/game/` |
| Image loading with single-format libraries only | own BMP loader (`src/engine/data/bmp.cpp`) |

## Beyond the mandatory part

- Three native platform layers (macOS, Linux, Windows) instead of a window library.
- A jointed runner and a kitten that follows her, animated in code: run cycle, jumps, a fall at
  the end of a run.
- Coins in lines that rise over the obstacles, a best distance, and a stumble instead of a crash
  when a jump lands on an obstacle.
- Menu, pause and game over screens in a distance-field font, with transitions between them.
- Mint, a narrator who comments on the run from a portrait and a speech bubble.
- A sky with a day cycle and the Bangkok skyline on the horizon, lit windows at night; distance
  fog; daylight through the openings of each room; lamps and screens as point lights.
- Transparent glass, and a post-process pass with an outline and a colour grade.
- Shaders and `assets/tuning.txt` (every number that shapes a run) reload while the game runs.
- 56 test suites (Catch2): the matrices, the parsers and loaders, the generator, the gameplay.

## Code layout

```
src/platform/   window, GL context, input and file access: one backend per OS
src/engine/     maths, GL loader, OBJ/BMP loading, shaders, the renderer (no OS calls)
src/game/       the runner: world generation, player, obstacles, rigs, screens, story
src/app/        command line, stats line, best distance file
src/main.cpp    the only file that sees all the layers
assets/         meshes, chunk prefabs, shaders, images, the interface font, tuning.txt, story.txt
tests/          the Catch2 test suites
third_party/    Khronos GL headers, Catch2 (tests only)
```

Dependencies point one way: game → engine → platform → OS.

## Credits

Interface font: Barlow Condensed, SIL Open Font License (`assets/fonts/OFL.txt`). Khronos headers
and Catch2: see `third_party/README.md`.
