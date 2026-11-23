# 42run Implementation Plan

Oct 16, 2026 · Artem Forkunov

A C++20 / OpenGL 4.1 endless runner for 42 Bangkok, built in five milestones so that a
defensible mandatory submission exists by the end of M2. The game layer is written once;
the platform layer is hand-written per OS (Cocoa on macOS, Win32 on Windows, X11 on Linux)
— no GLFW, no SDL. Educational project: you write the code; Claude Code explains, reviews
and scaffolds glue only.

## Where it stands (2026-11-19)

- **M0 to M2** are done and tagged `v0.2-mandatory`: three native backends, the GL loader, the
  math, shaders, meshes, textures, and a complete runner on colored cubes.
- **M3** is done. The game plays on the 42 Bangkok kit: 91 meshes, 12 chunk prefabs, a
  jointed runner with a kitten, coins, obstacles in three classes spawned in patterns from
  `assets/tuning.txt`, lamps and screens as point lights, on scenery and on obstacles alike.
  The art pass closed it on 2026-11-19.
- **M4** has distance fog, the fixed 120 Hz step, origin rebasing, daylight per room, the
  gradient sky with a day cycle, blended glass, a post-process pass with an outline, the
  runner's fall, and the interface v2: the menu, the pause and the game over as panels in a
  distance-field font, with the run hud in the same font. The housekeeping of M4.19 is done,
  the drawing left `Game` for `GameView` (M4.20), the renderer is four pass classes under
  one frame (M4.21), and `src/engine` and `src/game` are in folders by layer (M4.22). The
  story is in: Mint's eight faces as framed picture quads (M4.18a), her face beside a
  speech bubble (M4.18b), and a narrator that picks what she says from `story.txt` by what
  happens in the run and by its seed (M4.18c). Coins are the one pickup,
  in lines that rise over the obstacles a jump clears and weave between lanes (M4.23).
  A hit from above is a stumble that slows the run, and Mint calls it a near miss (M4.24,
  M4.18d). A change of screen blends the look and slides the interface, and the screen's
  keys wait for it (M4.25, which took in M4.6e).
  The run's look is six keys of the tuning file (M4.6d).
  The Bangkok skyline stands on the horizon, coloured by the hour (M4.11b).
  A last round of housekeeping took the duplicated code out of every layer (M4.26).
  Open: nothing planned. Optional: M4.9. Ideas for later, not planned: M4.3,
  M4.4.
- **M5** has not started.
- 56 test suites. CI builds and tests with GCC on Linux, MSVC on Windows (with clang-tidy) and
  AppleClang on macOS, and runs a lint job.
- How each finished step was really built is in [docs/HISTORY.md](docs/HISTORY.md), under the
  step's number. This file holds the plan lines and what is still to do.

## What is next

In this order. Each line is the short form; the full entry sits under its milestone.

1. **M5 Packaging**, then the evaluation README.

Optional, only if wanted: **M4.9 Sound**.

Ideas for later, not planned (set aside on 2026-11-19; the entries keep what was worked out):
**M4.3 Instanced rendering** (close to a thousand draw calls for about a hundred distinct
meshes) and **M4.4 Shadow map** (glass stays out of it, so sun reaches through windows). If
both are ever done, instancing goes first: shadows double the draw calls it removes.

Why this order: the coins of M4.23, the stumble of M4.24 and the screen transitions of
M4.25 came first because they change how a run plays and ends, and the art pass after them
met the game as it will be; it closed M3 on 2026-11-19. The housekeeping of M4.19, the
view of M4.20, the passes of M4.21 and the folders of M4.22 came first and are done, because
every step after them adds drawing: none of it should land in `Game`, and M4.17d let a whole
older layer go before more is drawn through the interface pass. The story's bubble needs the
interface's quads and text. The slide that was to finish the obstacle taxonomy was dropped
on 2026-11-19: the game has three obstacle classes. The post keys of M4.6d came before the
art pass because that pass is where the look and the pattern set get tuned by play.
Instancing and the shadow map were next and were set aside on 2026-11-19 as ideas for later.
The fade between looks was to wait until the picture is otherwise final; it moved up into M4.25 when the
screens' keys were tied to it.

## How to use this plan with Claude Code

Every step is sized for one sitting and ends with a **done when** check you can run yourself.
You type the game, engine and platform code; Claude Code is a tutor and reviewer, not an author.

**Claude Code writes:** the build glue (`CMakeLists.txt`, `CMakePresets.json`, the CI workflow,
the lint configs), every test (Catch2, one `tests/test_<topic>.cpp` per topic), the Python asset
tooling under `tools/` with the assets it generates, and the docs (this file and the READMEs).

**You write** (everything the subject grades): the platform layer, the GL loader, the math
library, the shaders, the mesh and texture loaders, the renderer, all game code, and
`src/app/`. Claude Code writes a body there only when you ask for that body in so many words.

**Prompt pattern for a step:**

```
Context: 42run, C++20 / OpenGL 4.1, plan in PLAN.md, repo conventions in CLAUDE.md.
I am implementing step M1.3 (shader program class). I write the code myself.
For this step: (1) explain the concepts I need in <= 10 lines, (2) list the pitfalls,
(3) propose the public interface only (header, no bodies), (4) wait.
After I paste my implementation: review it, point at bugs and style issues,
do not rewrite it.
```

Tick the boxes as you go. When a step is built another way than its line says, the line is
brought up to date here and a dated note in [docs/HISTORY.md](docs/HISTORY.md), under the
step's number, says what changed and why.

## Fixed decisions

| Decision                 | Choice                                                                                                                                                           | Why                                                                                   |
| ------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Language / standard      | C++20, `-Wall -Wextra -Werror` (`/W4 /WX` on MSVC); Objective-C++ for the macOS backend only                                                                     | Warnings-as-errors keeps three compilers honest                                       |
| Graphics API             | OpenGL **4.1 core** on all three OSes                                                                                                                            | macOS ceiling, satisfies the subject's ≥ 4.0; no compute, no `glDebugMessageCallback` |
| GL function loading      | Hand-written loader (`engine/gl/gl.hpp`: an X-macro table of the 54 entry points in use) fed by each backend's `glGetProcAddress`                                | Keeps the "direct OpenGL" rule unambiguous; no glad/GLEW                              |
| Window / input / context | Native OS APIs, written by you: Cocoa + NSOpenGLContext, Win32 + WGL, Xlib + GLX; Wayland + EGL optional later                                                   | No window library at all; real OS code, strong portfolio material                     |
| Build                    | CMake ≥ 3.22 + `CMakePresets.json`, system libraries only (no FetchContent)                                                                                      | One command per OS, works in CI and on the school's Ubuntu 22.04                      |
| Math                     | Own `vec2/vec3/vec4/mat4` header, column-major, unit-tested                                                                                                      | Subject requires own matrices; tests catch the transpose bug early                    |
| Mesh format              | OBJ (triangulated, `v/vt/vn`), own parser; faces after `usemtl glass` are drawn blended                                                                          | The asset kit already exports it                                                      |
| Texture format           | 24-bit uncompressed **BMP**, own loader: the palette, a mask (red emissive, green opacity) and the font atlas                                                    | PNG needs inflate; the palette is 128×96 px, the atlas one grey channel               |
| Chunk data               | Own line-based `.chunk` text format converted from `chunks.json` by Python                                                                                       | Avoids a JSON library in C++                                                          |
| Text                     | A distance-field atlas of Barlow Condensed (`tools/fontgen.py`) drawn as interface quads: the three screens and the run hud                                      | No font library; sharp at any size from one texture                                   |
| Assets at runtime        | `assets/` copied next to the binary; path resolved relative to the executable                                                                                    | Same code on all OSes, incl. the `.app` bundle                                        |
| Time step                | Fixed 120 Hz update (`engine::FixedStep`); render blends the last two steps                                                                                      | The same run at any frame rate; a seed replays exactly                                |
| Tuning                   | `assets/tuning.txt`, own `section.key value` lines, reloaded on save                                                                                             | Balance without a rebuild; the obstacle patterns are data                             |
| Tests                    | Catch2 v3 amalgamation vendored in `third_party/catch2`, tests only; a fake GL table                                                                             | No package manager; the renderer is tested without a context                          |

**Conventions** (match `assets/README.md`): metres, Y up, right-handed, CCW front faces,
track runs toward −Z, lanes at x = −2/0/+2, chunk length 12 m, floor top at y = 0, ceiling at
y = 3, props modelled facing +Z, runner root rotated 180°.

## Architecture

Dependencies point one way: **game → engine → platform → OS**.

- `game/` — the run, in four folders that each include only from the ones before them:
  `world/` (the space: boxes, the lane grid, the kit, chunks, generator, track, sky and
  daylight), `play/` (what happens in it: input, player, difficulty, patterns, the obstacle
  and collectible fields, the stumble), `rig/` (the runner's and the kitten's figures over one leg
  solver) and `view/` (what draws it: `GameView` with the meshes and the font, the
  screens). On top of them `Game`, the state and the rules, `update(dt, input)` at the
  fixed step, with the tuning file and the inspect mode; `GameView::render(game, renderer,
  alpha)` draws it. Sees only engine headers.
- `engine/` — seven folders, each including only from the ones before it: `gl/` (the
  loader), `math/` (vec, mat4, transforms), `io/` (files, text parsing, file watch), `time/`
  (fixed step, frame timer), `data/` (images and BMP, mesh data and OBJ, primitives),
  `gpu/` (shader with hot reload, mesh, texture, the off-screen target) and `render/` (the
  renderer, which owns the frame, over the four passes of `render/passes/`, with the
  camera, the scene types and the font). Every GL call goes through `gl.hpp`; no window,
  no input.
- `platform/` — `platform.hpp` interface, exactly one backend compiled per build (Cocoa M0.4,
  X11 M0.5, Win32 M0.6, a stub for builds without a window system, Wayland M5.6). Window +
  GL 4.1 context, key edges, the mouse, monotonic time, exe-relative asset root.
- `app/` — the executable's own testable logic: command line, stats line, the best distance
  file. Sees engine only, never platform or game.
- `main.cpp` — the only TU that sees all the layers: creates the Platform, loads GL pointers,
  maps platform input to game input, runs the frame loop.

### Repository layout

```
42run/
├─ CMakeLists.txt CMakePresets.json Makefile CLAUDE.md PLAN.md README.md pyproject.toml
├─ cmake/            warnings.cmake, backend.cmake, tidy.cmake
├─ assets/           models/*.obj, images/*.bmp, fonts/ui.{bmp,txt}, chunks/*.chunk,
│                    kit.txt, tuning.txt, story.txt, shaders/{objects,sky,post,ui}.{vert,frag};
│                    kit.json
│                    and chunks.json are the tooling's sources, palette.png and the mask PNG
│                    its images
├─ tools/            kitgen.py (+ kit_core.py and the pieces kit_base.py, kit_concept.py,
│                    kit_campus.py, kit_runner.py, kit_kitten.py), fontgen.py (+ fonts/),
│                    json2kit.py, json2chunk.py, png2bmp.py, portraits.py, assets.py (runs
│                    them all, checks freshness), common.py, preview.py, blender_check.py,
│                    blender_render.py
├─ third_party/      KHR/ GL/ (Khronos spec headers), catch2/ (tests only)
├─ src/
│  ├─ platform/      platform.hpp, cocoa/platform_cocoa.mm, win32/platform_win32.cpp,
│  │                 x11/platform_x11.cpp, stub/platform_stub.cpp, fs/{fs.hpp,fs_posix,fs_win}
│  ├─ engine/
│  │  ├─ gl/         gl
│  │  ├─ math/       vec, mat4, transform, constants, spring (headers only)
│  │  ├─ io/         io, parsing, file_watch
│  │  ├─ time/       fixed_step, frame_timer
│  │  ├─ data/       image, bmp, mesh_data, obj, primitives
│  │  ├─ gpu/        shader, mesh, texture, render_target
│  │  └─ render/     renderer, camera, scene, frame_stats, ui_quad, font;
│  │                 passes/{sky,object,post,ui}_pass, passes/{frame_view,texture_units}.hpp
│  ├─ game/          game, tuning, inspector
│  │  ├─ world/      aabb, lanes, lane_occupancy, tags, kit, chunk, generator, track, sky,
│  │  │              daylight
│  │  ├─ play/       input, player, difficulty, pattern, run_shape, obstacles, collectibles,
│  │  │              stumble
│  │  ├─ rig/        leg, runner, kitten
│  │  ├─ story/      face, story, narrator (M4.18c)
│  │  └─ view/       game_view, mesh_registry, screens, portraits
│  ├─ app/           options, frame_reporter, best_distance
│  └─ main.cpp
├─ tests/            test_<topic>.cpp, 56 suites; support/ (the shared fake GL, the renderer
│                    tests' fake, interface quad capture, uniform names, approximate matchers,
│                    shipped assets, game harness, rig helpers, temp dir, stderr capture,
│                    allocation counter, fixture paths); fixtures/
├─ docs/             HISTORY.md (the as-built notes), the concept image, the four interface
│                    mockups, portraits/ (the eight faces of M4.18), skyline/ (M4.11b)
└─ .github/workflows/ci.yml
```

### Platform interface

```cpp
// src/platform/platform.hpp, condensed
namespace platform {

struct Dimension { int width{0}; int height{0}; };                    // pixels
struct WindowDesc { Dimension dimension{1280, 720}; const char* title{"42run"}; bool vsync{true}; };

enum class Key : std::uint8_t { Left, Right, Up, Down, Space, Escape, Enter, R, Q, F1, Count };

struct MouseState { float x, y, dx, dy, scroll; bool leftButtonDown, rightButtonDown; };

struct InputState {
    std::array<bool, kKeyCount> down{};     // held during this poll
    std::array<bool, kKeyCount> pressed{};  // went down since the previous poll (edge)
    MouseState mouse{};
};

class Platform {
public:
    virtual ~Platform() = default;
    [[nodiscard]] virtual bool init(const WindowDesc& desc) = 0;  // window + GL 4.1 core context
    virtual void pollEvents(InputState& input) = 0;               // drains the OS queue
    virtual void swapBuffers() = 0;
    virtual void* glGetProcAddress(const char* name) = 0;         // wgl / glX / dlsym
    [[nodiscard]] virtual Dimension framebufferSize() const = 0;  // pixels, not points (HiDPI)
    [[nodiscard]] virtual bool shouldClose() const = 0;
    [[nodiscard]] virtual double now() const = 0;                 // seconds, monotonic
    [[nodiscard]] virtual std::string assetRoot() const = 0;      // assets/ next to the exe
};

std::unique_ptr<Platform> createPlatform();  // defined by whichever backend is compiled in

} // namespace platform
```

Each backend maps OS virtual keys to `Key` in one table; no `HWND`, `NSWindow*` or `Display*`
leaks into the interface.

### Main loop

```cpp
// src/main.cpp, condensed: every create() prints its own failure and main returns 1
auto platform = platform::createPlatform();
if (!platform->init({})) return 1;
gl::load([&](const char* name) { return platform->glGetProcAddress(name); });
auto renderer = engine::Renderer::create(assetRoot);
auto game = game::Game::create(assetRoot, seed, tuning);

engine::FixedStep fixedStep;  // 120 Hz
game::Input pending{};
while (!platform->shouldClose() && !frameTimer.frameLimitReached() && !game->quitRequested()) {
    const float dt = frameTimer.tick(platform->now());
    reloadTuningIfChanged(tuningWatch, *game);
    platform->pollEvents(platformInput);

    // A frame may run no step at all: key edges wait in `pending` until a step reads them.
    pending = game::mergeInput(pending, mapInput(platformInput, dt));
    for (int steps = fixedStep.consume(dt); steps > 0; --steps) {
        game->update(fixedStep.stepSeconds(), pending);
        pending = {};  // an edge is seen by one step only
    }

    const platform::Dimension size = platform->framebufferSize();
    renderer->beginFrame(size.width, size.height, game->camera(fixedStep.alpha()));
    game->render(*renderer, fixedStep.alpha());  // blends the last two steps
    const engine::FrameStats stats = renderer->endFrame();
    platform->swapBuffers();
}
```

The update runs at a fixed 120 Hz since M4.2, so a seed replays the same run at any frame
rate. The loop also ends when the game asks to quit (Q on any of the three screens) or `--frames N` runs
out. The stats line, the best distance file and the tuning reload are `src/app/` and
`engine::FileWatch`, left out of the sketch.

## Build system and cross-platform matrix

`cmake/backend.cmake` picks the backend from `CMAKE_SYSTEM_NAME` (override with
`-DRUN_PLATFORM=cocoa|win32|x11|stub`) and links only that OS's libraries.

| Platform                       | Toolchain                                              | Backend                                   | Link                                                             | Packaging                                   |
| ------------------------------ | ------------------------------------------------------ | ----------------------------------------- | ---------------------------------------------------------------- | ------------------------------------------- |
| macOS 13+ (arm64 + x86_64)     | Apple clang 15+, Ninja, Xcode CLT                      | `platform_cocoa.mm`                       | `-framework Cocoa -framework OpenGL`, `-DGL_SILENCE_DEPRECATION` | `42run.app`, assets in `Contents/Resources` |
| Windows 10/11 x64              | MSVC 2022 or newer (`/std:c++20 /W4 /WX /permissive-`) | `platform_win32.cpp`                      | `opengl32 gdi32 user32 shcore`                                   | `42run.exe` + `assets/` zip                 |
| Linux (Ubuntu 22.04+, NixOS)   | GCC 10+ / Clang 16+, Ninja or Make                     | `platform_x11.cpp` (Wayland via XWayland) | `X11 GL` (+ `Xext`)                                              | tarball, optional AppImage                  |
| Linux Wayland (optional, M5.6) | same                                                   | `platform_wayland.cpp`                    | `wayland-client wayland-egl EGL xkbcommon`                       | same tarball, chosen by `WAYLAND_DISPLAY`   |

**Key CMake pieces** (Claude Code may write; you read every line):

- `cmake/backend.cmake`: Apple → Cocoa + frameworks (enable `OBJCXX` only here); WIN32 →
  Win32 + `opengl32 gdi32 user32`; else → X11 + `find_package(X11)` + `find_package(OpenGL)`.
- `cmake/warnings.cmake`: interface target `project_warnings` linked into all three libraries.
- Post-build copy of `assets/` next to the binary (into the bundle on macOS).
- `cmake/tidy.cmake`: with `RUN_CLANG_TIDY=ON`, which the Windows presets set, CMake runs
  clang-tidy on every source it compiles. Its findings are warnings in the log, never errors.
- Presets: `macos-debug`, `macos-release`, `windows-debug`, `windows-release`, `linux-debug`,
  `linux-release`, `linux-asan`; build and test presets with the same names. A
  `linux-wayland` preset comes with M5.6.
- `enable_testing()` + `add_test` per test; a `--frames N` flag so Linux CI runs the game
  under `xvfb-run` (llvmpipe). A `--screenshot file.bmp` flag and a frame diff were planned
  here and never built: the smoke test only checks that the frames draw and the exit code is 0.

**CI**: matrix ubuntu / windows / macos — checkout, `cmake --preset`, `cmake --build --preset`,
`ctest --preset`. Linux installs `libx11-dev libgl1-mesa-dev xvfb`. Linux job also runs the
game for 3 frames under `xvfb-run`; a separate lint job runs ruff, pyright, the two asset
checks and clang-format.

**Daily workflow**: develop on the Mac, build Linux in the NixOS VM (X11/Wayland check, ASan),
build Windows on a VM or cluster machine before each milestone gate.

## M0 — Repo, build skeleton, blank window

Goal: `cmake --preset <os>-debug && cmake --build --preset <os>-debug` opens a 1280×720 window
with a 4.1 core context on all three OSes using only OS APIs, and CI is green. Mac first,
then X11, then Win32.

- [x] **M0.1** Repo with the layout above, `CLAUDE.md`, `PLAN.md`, `.clang-format`,
      `.gitignore`, `.editorconfig`, Khronos headers in `third_party/`. _Claude Code may write._

- [x] **M0.2** Top-level CMake with the three libraries + executable, `project_warnings`,
      presets, `cmake/backend.cmake`; `CMAKE_EXPORT_COMPILE_COMMANDS=ON` with
      `compile_commands.json` symlinked to the repo root for clangd. _Claude Code may write; you review._
      Done when: an empty `main.cpp` builds with zero warnings on the Mac.
- [x] **M0.3** `platform.hpp` (yours) plus a `KeyMap` comment listing OS codes per `Key`.
      Done when: `main.cpp` compiles against it with a stub backend whose `init` returns false.
- [x] **M0.4 macOS backend** (`platform_cocoa.mm`): `NSApplication` with
      `NSApplicationActivationPolicyRegular` + `finishLaunching`; `NSWindow` (titled, closable,
      resizable) holding an `NSView` subclass (`acceptsFirstResponder` → YES, `keyDown:`/`keyUp:`
      via `keyCode` → `Key`, ignore `isARepeat`); `NSOpenGLPixelFormat` with
      `NSOpenGLProfileVersion4_1Core`, double buffer, depth 24; `NSOpenGLContext` with
      `wantsBestResolutionOpenGLSurface = YES`; pump with
      `nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast]` + `sendEvent:`;
      `windowShouldClose:` sets the flag; `[ctx flushBuffer]`; vsync via
      `NSOpenGLContextParameterSwapInterval`; `now()` = `clock_gettime(CLOCK_MONOTONIC)`;
      `dlsym(RTLD_DEFAULT, name)`; framebuffer = `convertRectToBacking:`; `[ctx update]` on resize.
      Done when: opens from Finder and Terminal, Escape closes, Retina reports 2560×1440 for
      1280×720, `GL_VERSION` starts with `4.1`.

- [x] **M0.5 Linux X11 backend** (`platform_x11.cpp`): `XOpenDisplay`; `glXChooseFBConfig` →
      `glXGetVisualFromFBConfig` → `XCreateColormap` + `XCreateWindow` (Key press/release,
      StructureNotify); `glXCreateContextAttribsARB` (4.1 core) via `glXGetProcAddressARB`;
      `WM_DELETE_WINDOW`; `XkbSetDetectableAutoRepeat`; `XLookupKeysym` → `Key`;
      `ConfigureNotify` size; `glXSwapBuffers`, `glXSwapIntervalEXT` if present.
      Done when: runs in the NixOS VM under X11 and Wayland (XWayland), and
      `LIBGL_ALWAYS_SOFTWARE=1` still gives 4.1+.
- [x] **M0.6 Windows backend** (`platform_win32.cpp`): per-monitor-v2 DPI awareness first;
      dummy window + legacy context only to fetch `wglChoosePixelFormatARB`,
      `wglCreateContextAttribsARB`, `wglSwapIntervalEXT`; real `WS_OVERLAPPEDWINDOW` window with a
      4.1 core context; `WndProc` for `WM_KEYDOWN/UP` (ignore lParam bit 30), `WM_SIZE`, `WM_CLOSE`;
      `PeekMessageW` loop; `SwapBuffers`; QPC timing; `wglGetProcAddress` with
      `GetProcAddress(opengl32.dll)` fallback; `NOMINMAX` + `WIN32_LEAN_AND_MEAN`.
      Done when: crisp 1920×1080 framebuffer on a 150 % display and `/W4 /WX` passes.

- [x] **M0.7** `fs_posix.cpp` / `fs_win.cpp`: exe directory (`_NSGetExecutablePath` + `realpath`,
      `GetModuleFileNameW`, `readlink("/proc/self/exe")`) → `assetRoot()`; `.app/Contents/MacOS/`
      → `../Resources/assets`; `readFile(path) -> std::vector<uint8_t>`.
      Done when: a test reads `assets/palette.bmp` from the build dir on each OS.
- [x] **M0.8** Temporary `glClearColor(0.16, 0.17, 0.20, 1)` + `glClear` via a raw function
      pointer. Commit a screenshot per OS to `docs/progress/m0/`.
- [x] **M0.9** CI workflow (three OSes, build + ctest, Linux `xvfb-run` smoke).
      _Claude Code may write._ Done when: all three jobs green on a pushed branch.
- [x] **M0.10** Tag `v0.0-window`. Record toolchain and OS versions in `README.md`.

Concepts: why a GL context needs a pixel format first (and Windows' dummy window), why
`wglGetProcAddress`/`glXGetProcAddressARB` exist and what `dlsym` does on macOS, what core
profile forbids, macOS forward-compatible 4.1 core + deprecation silencing, points vs pixels
per OS, the Objective-C++ bridge (`.mm`, ARC, `@autoreleasepool` per frame), X11 autorepeat,
XWayland.

## M1 — Graphics foundation

Goal: a textured kit OBJ spins under a camera you control, lit by your shader, with your
matrices. All in `engine/`; `game/` still empty.

- [x] **M1.1 GL loader** (`gl.hpp/.cpp`): X-macro list of ~80 GL 4.1 functions, typedefs from
      `<GL/glcorearb.h>`, `gl::load(getProc)` fails loudly on null, `GL_CHECK(expr)` in Debug.
      Done when: 0 missing functions on all three OSes.
- [x] **M1.2 Math** (`vec.hpp`, `mat4.hpp`, `transform.hpp`): vec ops, `dot/cross/normalize/length`;
      column-major `mat4` with `operator*`, `identity`, `translate`, `scale`, `rotateX/Y/Z`,
      `perspective`, `lookAt`, `ortho`, `inverse`, `transpose`. Done when: `tests/test_math.cpp`
      passes — `M * inverse(M) ≈ I`; perspective maps z = −near → −1, z = −far → +1; lookAt from
      (0,0,5) puts origin at camera z = −5; rotation order matches the kit's `T @ RY @ RX`.
- [x] **M1.3 Shader class**: compile/link from two sources, uniform cache (`setMat4/Vec3/Float/Int`),
      info log, mtime-based `reloadIfChanged()`. Done when: a bad shader prints the GLSL error with
      the file name and the program survives.

- [x] **M1.4 First triangle**: VAO + VBO, `#version 410 core`. Done when: renders on all three
      OSes (screenshots in `docs/`).

- [x] **M1.5 Mesh + OBJ loader**: `Mesh` owns VAO/VBO/EBO, interleaved pos/normal/uv; parse
      `v/vt/vn`, `f a/b/c`, dedupe with a hash map, triangles only. Done when: `tests/test_obj.cpp`
      loads `desk.obj` → 32 vertices / 48 triangles; draws in solid color.

- [x] **M1.6 Camera**: `{ pos, target, fovY }` → view/projection; debug orbit on mouse drag.
      Done when: desk orbits without distortion across window resizes.

- [x] **M1.7 BMP loader + Texture**: 54-byte header, bottom-up rows, BGR, `GL_RGB8`,
      `GL_NEAREST`, no mipmaps; run `tools/png2bmp.py` for `assets/palette.bmp`.
      Done when: desk shows wood and charcoal, not a blurred average.

- [x] **M1.8 Lighting**: directional Lambert, then the 3-step toon ramp from `assets/README.md`;
      normal matrix = `transpose(inverse(mat3(model)))`. Done when: rotating `spirit_house` shows
      three distinct bands.
- [x] **M1.9 Renderer skeleton**: `beginFrame(w,h)` (viewport, clear, depth, culling),
      `submit(mesh, model)`, `endFrame()` sorted by mesh. Done when: 200 desks at 60 fps in Debug.

Concepts: column-major `m[col*4+row]`, homogeneous coords and the perspective divide,
inverse-transpose normals, VAO/VBO ownership and rule of five, `GL_NEAREST` and the palette trick.

## M2 — Ugly but complete 42run

Goal: every mandatory requirement works with colored cubes (single `cube.obj` + palette).
At the end of M2 the project is defensible.

- [x] **M2.1 Game skeleton**: `Game::update/render`, `GameState { Running, GameOver }`, `Timer`.
      Done when: loop runs, Escape quits.
- [x] **M2.2 Player on lanes**: `{ lane, x, y, vy, state }`; x eases to `lane * 2` with
      `x += (target - x) * (1 - exp(-k*dt))`; Space jumps if grounded; gravity. Camera at
      `(0, 2.5, z + 3)` looking at `(0, 1.1, z - 8)`. Done when: smooth lane changes, lands on y = 0
      without jitter, jump clears 1.0 m and lasts ≈ 0.6 s.
- [x] **M2.3 Endless track**: z decreases at `speed`; ring buffer of `Chunk`s recycled to the
      front. Done when: ten minutes with no gaps and no per-frame allocation (`operator new` counter).
- [x] **M2.4 Chunk format + loader**: `json2chunk.py` → `assets/chunks/<name>.chunk`
      (`asset x y z rotY scale`, `#` comments, `tags:` / `exit_y:` headers); parser with
      `std::getline` + `std::from_chars`; three hand-written cube chunks.
      Done when: `tests/test_chunk.cpp` round-trips a fixture and rejects a bad line with `file:line`.
- [x] **M2.5 Generator**: seeded `std::mt19937` (log the seed), pick by tag, never two `feature`
      chunks in a row, first two chunks after restart obstacle-free.
      Done when: a fixed seed gives the same sequence twice.
- [x] **M2.6 Collision**: AABBs from `kit.json` bounds (swap x/z for 90° rotY); player AABB
      0.5 × 1.7 × 0.4; test current + next chunk; collectibles use spheres.
      Done when: `tests/test_collision.cpp` covers miss, lane hit, jump-over clear, land-on-top;
      F1 wireframes match the cubes.
- [x] **M2.7 Game over + restart**: hit → GameOver, speed 0, camera stops; R/Enter restarts
      with a new seed. Done when: ten restarts leak nothing.
- [x] **M2.8 Distance meter**: `distance += speed * dt`; digit meshes (`tools/digits.py`) in
      ortho, top-right, depth off. Done when: matches a stopwatch within 1 % over 60 s.
- [x] **M2.9 Difficulty curve**: `speed = min(base + distance * k, maxSpeed)`; density via tags.
      Done when: a first-time player survives ≈ 30–60 s.
- [x] **M2.10 Gate review**: tick every subject line (see appendix) against a feature; tag
      `v0.2-mandatory`. **Hard gate before M3.**
- [x] **M2.11 Housekeeping** (pre-M3 audit, tier 1): file I/O reports the OS reason, one parse
      diagnostic formatter, parenthesised vector init everywhere, direct includes, dead API out.
- [x] **M2.12 Housekeeping** (pre-M3 audit, tier 2): one `release()` per RAII type, one Track loop,
      one GL info-log reader, named camera rig, `ChunkPrefab`, `engine/data/primitives.hpp`.
- [x] **M2.13 main.cpp split**: command-line parsing and the stats line leave main.cpp for a testable
      `app` library.
- [x] **M2.14 Comment convention**: one style for declaration comments, applied to every header.

Concepts: frame-rate-independent easing, ring buffer vs `std::deque`, seeded RNG vs `rand()`,
swept vs discrete AABB (discrete is fine; cap dt).

## M3 — Art integration

Goal: cubes become the 42 Bangkok kit; runner is the hoodie character with the cat; the eight
chunk prefabs are the track. No new engine features.

- [x] **M3.1 Asset registry**: `assets.cpp` loads every OBJ from `assets/kit.txt`
      (`name file tris`) into `std::vector<Mesh>` + `unordered_map<string, MeshId>`.
      Done when: all 46 meshes load in < 200 ms (Release); log prints the triangle total.
- [x] **M3.2 Prefab chunks**: all eight prefabs (`filler`, `lab`, `corridor`, `elevation`,
      `atrium`, `bridge`, `thai`, `start`); `stairs` carries `exit_y`, track keeps `baseY`; add
      `stairs_down`. Done when: a 5-minute run shows all types and no stair clipping
      (ramp `y_floor = baseY + 0.5 * (z0 - z)`).
- [x] **M3.3 Character rig**: six parts from `kit.json` attach offsets;
      `root = T(x, 0.8 + jumpY, z) * Ry(180°)`, limbs `Rx(±A sin(ωt))`, head bob, jump pose.
      Done when: reads as running at 8 m/s, feet don't sink.
- [x] **M3.4 Cat companion**: three parts, x = −0.65, tail `Rz(sin)`, 80 ms lane lag. Cosmetic.
- [x] **M3.5 Collectibles + score**: coin / thai_tea / thai_flower / royal_emblem (1/2/3/10),
      spin + bob, 0.15 s pop, recycle; HUD shows distance + score.
      Done when: never double-counts across a chunk recycle.
- [x] **M3.6 Obstacle semantics**: `jump` (crate, box, barrier, low_bar, fallen_monitor,
      turnstile) vs `dodge` (chair_stack, box_stack); always a solvable lane; low_bar spans two lanes.
      Also: `start` doubles as the generator's easy pool, so `entrance` (an outdoor plaza) recurs
      mid-run; give `straight` an `easy` tag, point `GeneratorRules`' easy picks at it and keep
      `start` for the opening three chunks only. Decide the barrier in front of stairs_down's ramp
      (local z = -3, lane 0; the outer lanes pass it since the railing fix below).
      The 1 m `jump` obstacles (barrier, crate, turnstile) equal the 1 m jump apex, so they clear
      only at the apex instant: raise `jumpHeight` or lower the assets. As of M3.2 every chunk has
      a route (stairs and stairs_down through the outer lanes).
- [x] **M3.7 Scene dressing**: ceiling, lights, lanterns; `white` and `screen_glow` swatches
      emissive via `uEmissiveMask`. Done when: monitors glow in the dark corridor, one shader.
- [x] **M3.7b Room brightness**: the generator picks a light level per slot (1, 0.55 or 0.25;
      outdoor chunks and the flat-start picks stay 1), the vertex shader blends between slots over
      4 m. Done when: one chunk shows up lit and dark on the same seed, no step at a chunk edge,
      the HUD unaffected.
- [x] **M3.7c Point lights**: lamps and screens are light sources; a `light` line per kit asset
      (offset, color, reach), gathered per frame from the ring, nearest sixty-four uploaded as
      uniform arrays, summed per fragment with a hard reach. Done when: pools of light on the
      floor under the strip lights, a warm glow under each lantern, a teal wash on each desk;
      lit rooms do not blow out; zero allocations.
- [x] **M3.7d Tuning file**: every number that shapes a run (`player.*`, `difficulty.*`,
      `generator.*`, `spawn.*`) in `assets/tuning.txt`, loaded with `--tuning FILE` and reloaded
      when the file changes; the lanterns no longer block the view. Done when: a saved edit
      shows in the running game within a frame, a bad save keeps the old values and prints one
      line, the shipped file equals the defaults, zero allocations on reload.
- [x] **M3.7e Patterns as rows**: a pattern is rows of `.JD` cells, one per metre, written in
      `assets/tuning.txt` as `pattern <name> <weight> <unlock> <row>...`; the file is an asset the
      game always loads and hot-reloads; one-lane pieces only. Done when: `trackdump` shows `DJD`
      walls and multi-row corridors from the file alone, a pattern edit shows in the running
      game on save, no C++ names a pattern or a lane count, zero allocations on reload.
- [x] **M3.7f The pattern owns its gap and its difficulty**: `pattern <name> <weight>
      <difficulty> <gap> <rows>`; the gap after a stamp is the stamp's own, in seconds times the
      speed; patterns are drawn through a triangular window around the ramp progress
      (`spawn.difficultyWindow`); no global gap. Done when: trackdump shows the hard patterns
      taking over past the ramp's middle and the singles fading, "free metres between events" min
      equals the smallest gap at that speed, zero allocations on reload.
- [x] **M3.8 Art pass**: orbit-walk the chunks; fix lane collisions, z-fighting, pop-in
      (far plane 80 m, clear color = fog color). The walk is the inspect mode (F1). Closed on
      2026-11-19 on the user's word: one thing to fix, and the rest of what was on the list
      looks good as it is. **The fix:** a hurdle could stand one cell past the top of a
      rising ramp, where no jump clears it: the takeoff is on the ramp, from a lower floor.
      Past the top of a rising ramp the spawner now keeps `ObstacleField::runUpCells(run)`
      cells clear, half a jump's length at the curve's speed (3 at 8 m/s, 5 at 16); before a
      ramp, and around one that falls, the one cell of `kRampMargin` stays. `fill` takes the
      `RunShape` the coins take, which moved to `play/run_shape.hpp`. `tools/json2chunk.py`
      refuses a chunk whose rising ramp leaves less than 5 m before its far edge, since the
      zone is kept slot by slot.
      Done when: every chunk has been walked in the inspect mode by day and by night, and what
      was found is fixed in the data or filed as a step.
- [x] **M3.9 Obstacle taxonomy**: every obstacle reads at a glance as one of three classes with a
      fixed top: **hop** 0.5 m (at most 1.0 m deep), **hurdle** 1.0 m (at most 0.6 m deep),
      **dodge** at least 1.8 m. A fourth, **slide** with its underside at 1.1 m, was planned as
      M4.8 and dropped on 2026-11-19. No obstacle top in the dead band
      (1.05, 1.8): it would look jumpable and not be. The jump (apex 1.25 m, 0.6 s) is above a
      hop for 0.46 s and above a hurdle for 0.27 s, so at 8 m/s the timing window is about 0.37 s
      over a hop and 0.14 s over a hurdle (`window = T * sqrt(1 - top / apex) - (depth + 0.4) / v`).
      Asset side (tooling, Claude may write): heights snapped in `kitgen.py`, `json2kit.py --check`
      rejects an obstacle outside the bands. Game side (yours, later): a class on `ObstacleSpec`
      and `j`/`J`/`D`/`S` pattern rows; until then hop and hurdle both count as `J`.
      Done when: `json2kit.py --check` passes with the band rule and every obstacle line in
      kit.txt is a hop, hurdle or dodge.
- [x] **M3.10 Campus chunks**: chunks and props from the campus photos (project Library,
      IMG_6258-6293): `sky_walk` reworked as the orange-truss skybridge over the railway,
      `food_arcade` (stall fronts, garden rail), `parking` (motorbikes, carport, brick block),
      `gate_lobby` (speed gates, roller shutters, gloss floor). New obstacles: `cone_bar` and
      `poufs` (hop), `barricade` (hurdle), `kiosk`, `banner_stand` and `menu_board` (dodge;
      `menu_board` is the first outdoor dodge). Later candidates: `covered_walkway`,
      `painted_avenue`, `lift_lobby_42`, `kllc_steps`, `glass_corridor`.
      Done when: the asset checks pass, every new chunk leaves the lanes clear and renders in
      `blender_render.py chunks`.
- [x] **M3.11 Vivid pass**: the nine existing chunks get the campus colours: white gloss floor
      and light ceiling indoors, teal 42 and saffron accents, greenery, brick outside.
      Done when: before/after renders in `docs/kit/` show each chunk with at least one accent
      colour beyond the grey and beige base.
- [x] **M3.12 Obstacle classes in code** (yours; Claude writes the tests): the game learns the
      M3.9 bands, so a pattern can ask for a hop or a hurdle instead of "something jumpable".
      Concepts: the class is still derived from the kit bounds against the jump, never authored
      in the kit (adding an obstacle stays a kit edit); a hop and a hurdle are both passable by
      jumping, so passability does not change, only which kinds a cell may draw.
      Proposed interface (no bodies):
      ```cpp
      // game/world/lane_occupancy.hpp: stronger kinds still win a cell, passable ones sort first
      enum class CellKind : std::uint8_t { Free, Hop, Hurdle, Dodge };
      // game/play/obstacles.hpp
      static constexpr float kHopMaxTop{0.75F}; // m; a jumpable top at or below is a hop
      /** Hop at or under kHopMaxTop, Hurdle up to `maxJumpTop`, Dodge above (m). */
      [[nodiscard]] static CellKind kindFor(const KitAsset& asset, float maxJumpTop) noexcept;
      // game/play/pattern.hpp: row glyphs `.` `j` `J` `D`
      [[nodiscard]] bool parsePatternRow(std::string_view token, PatternRow& out) noexcept;
      [[nodiscard]] char cellGlyph(CellKind kind) noexcept;
      ```
      Pitfalls: every `== CellKind::Jump` test becomes "Hop or Hurdle" (`hasPassableLane`, the
      collectible rows, the inspector colours); `setMaxJumpTop` must re-run `kindFor`, and a
      higher jump can turn a Dodge into a Hurdle but never into a Hop; `ObstacleField::create`'s
      "a Jump kind and a Dodge kind exist" check becomes per class a pattern uses; `J` in an old
      tuning file now means hurdle only. Data (Claude may write): `assets/tuning.txt` splits
      `single_jump` into an early `single_hop` (`.j.`) and a later `single_hurdle` (`.J.`), and
      `hurdle_wall` becomes `DjD` early and `DJD` late.
      Done when: test_lanes, test_pattern, test_obstacles and test_game cover hop vs hurdle
      (classes from the real kit: hops box/cone_bar/poufs, hurdles barrier/barricade/crate/
      turnstile), and a run at difficulty 0 spawns hops before hurdles.
      A fourth class, `Slide` with the glyph `S`, was to extend the same enum in M4.8; that
      step was dropped on 2026-11-19, so the enum is complete as it is.
- [x] **M3.13 Lights from live obstacles** (yours; Claude writes the tests): `kit.txt` gives the
      `kiosk` a `light` line, and nothing reads it. `Game::render` gathers point lights only
      from chunk placements, and a chunk may not place an obstacle, so a spawned kiosk glows
      through the emissive mask and casts no light.
      Concepts: a light is a kit fact, `KitAsset::light`, whoever places the asset; the
      nearest-64 cut that follows the loop does not care where a light came from.
      Pitfalls: an obstacle moves with the rebase, so take its position at render time; a
      retired pool slot must not light anything; the light's offset is in model space and goes
      through the obstacle's model matrix, like a placement's.
      Done when: a kiosk lights the floor in front of it, a frame with more than 64 lights
      still keeps the nearest 64, and a kit with no lit obstacle renders as before.

Concepts: transform hierarchies (parent-first), sin phase offsets in a run cycle, object
pooling, interleaved vs separate vertex buffers.

## M4 — Rendering polish and bonuses

- [x] **M4.1 Distance fog** (linear, distance from the eye). Done when: no visible chunk edge on
      spawn.
- [x] **M4.2 Fixed timestep** (120 Hz accumulator, interpolated render).
      Done when: lane changes identical at 30 and 144 fps.
- **M4.3 Instanced rendering**, an idea for later, not planned since 2026-11-19 (per-instance
      `mat4`, divisor 1, `glDrawElementsInstanced`).
      The menu frame on 2026-11-12: 863 meshes submitted, 948 draw calls, 52 of them blended,
      96 VAO binds. That was before the 33 rig parts and the interface quads, each a draw of
      its own: measure again when the step starts. A mesh with a blended tail needs two
      instanced draws, one per index range.
      Done when: the scene's draw calls fall to about one per distinct mesh, near the count
      of VAO binds, and the Debug frame time drops measurably.
- **M4.4 Shadow map**, an idea for later, not planned since 2026-11-19 (ortho sun fitted to
      next 30 m, PCF 3×3, slope-scaled bias).
      Glass stays out of the shadow pass: draw `opaqueIndexCount()` only, and the sun reaches
      through windows and the skybridge roof for free.
      Done when: runner shadow follows the jump, no acne.
- [x] **M4.5 Origin rebasing** (shift z by 500 m once the player is
      500 m from the origin).
      Done when: no jitter after 30 minutes.
- [x] **M4.6 Post-process** (FBO, full-screen triangle, vignette, grade, optional outline).
      The framebuffer wraps the sky, opaque and glass passes; the wireframes and the HUD are
      drawn after the resolve. `engine::fullScreenTriangle()` already carries uv 0..2 for it.
- [x] **M4.6b Screens through the post pass.** `Game::kScreenDim` and `skyTintOf` go. The sky
      and the daylight zones are the run's in every state. A screen is a `PostSettings` chosen
      by state: darker and nearly gray behind the menu and the pause, gray then red behind
      game over, neutral while inspecting. No engine or shader change: `tint` is the dim.
      **Done when** the uploaded sky and zone values on a screen equal the run's, the post
      settings differ by state, and white text reads over a lamp and over a lit screen.
- [x] **M4.6c Outline.** `post.frag` reads the scene's depth texture on a second unit,
      turns depth into eye distance, and darkens a pixel whose neighbors sit at a different
      distance. `PostSettings` gains the strength; the renderer binds the depth texture and
      uploads the texel size and the clip planes. The line fades out with the fog, so the far
      end of the track is not a tangle of lines. Glass writes no depth and gets no line.
      **Done when** obstacles and the runner carry a line against the floor and the sky, the
      line is gone by the fog's end, and strength 0 reproduces the picture exactly.
      Depth alone misses a crease between two faces at one distance. Normals would catch it
      and need a second color attachment; only if the depth line is not enough.
- [x] **M4.6d Post keys in the tuning file** (written by Claude on request, tests included).
      `post.vignette`, `post.saturation`, `post.contrast`, `post.outline`, `post.outlineStart`
      and `post.outlineEnd` in `assets/tuning.txt`, read into the `PostSettings` member `post`
      of `GameTuning`, whose defaults are the run's look. `Game::postTuning()` hands it to the
      view, and `GameView::postOf(state, run)` builds each state's look from it: the run's own
      in a run, and behind a screen the constant `kPausePost` or `kGameOverPost` with the
      run's three outline fields. `GameView::kPost` is gone. No key for the tint: a run does
      not use one. The outline's end must be above its start, the parser's one rule across
      two lines. As for every key, the file must equal the struct's defaults.
      **Done when** saving the file with another vignette changes the picture of a running
      game, with no restart, and a bad value prints one line and keeps the old look.
> **2026-11-13 note (M4.6d, why):** the first numbers of M4.6 were invisible and the outline
> went 0.3, then 0.5, each try a rebuild. The file already reloads on save.
- [x] **M4.6e Fade between looks.** Folded into M4.25 on 2026-11-19, as its part b, when
      the fade was widened to the interface and tied to the keys. Ticked with it.
- [x] **M4.6f Outline from normals** (written by Claude on request, the three shaders
      included; tests too). The depth line misses a crease between two faces at one
      distance, such as the front edges of a box seen from above. `RenderTarget` has a second
      color texture for each pixel's world normal, chosen with `glDrawBuffers` when the target
      is made. `objects.frag` writes the normal there and `sky.frag` writes "no surface";
      `post.frag` reads it on `kSceneNormalTextureUnit` and draws a line where a neighbour's
      normal is turned away, between 45 degrees, which an eight-sided coin or limb has from
      face to face, and 90, a box. Glass leaves the normal under it alone. Both faces must be
      two pixels wide at the edge: where two boxes meet flush, the side face between them
      wins a pixel here and there, and without that rule every seam of the floor got a line
      that flickered. The crease line is 0.6 of the silhouette's, and fades and switches off
      with it.
- [x] **M4.7 Menu / pause / game-over** (mesh-text screens, best distance saved next to the exe).
- [ ] **M4.9 Sound** (optional; behind `Platform::playSound`, or miniaudio declared in README).
- [x] **M4.10 Daylight from openings**: light comes from outside through openings; everything
      else is a lamp. Three rules: (1) one outside light level for the world; (2) a place's
      daylight is the outside level times its daylight factor; (3) artificial light is point
      lights only.
  - [x] **a. A daylight factor per prefab.** The daylight factor is the lighting term: inside
        light over outside light. `tools/json2chunk.py` measures each prefab's openness, the
        open share of its shell (half from the ceiling over its floor, half from the two side
        walls: no ceiling tile, `wall_glass`, `wall_window`, no wall at all), from its
        placements and the `envelope` entries in `kit.json`, and writes `sqrt(openness)` as
        `daylightFactor` in the `.chunk` file; the game never names an asset and never sees the
        openness. A slot's brightness zone is `max(light.floor, light.outside * factor)`: no
        engine or shader change. A run opens under open sky: the first `flatStart` picks are
        flat chunks tagged `start`, and only `entrance` carries the tag.
        Done when: `open_space` is never dark, `stairs` is lit by its lamps and the floor, and
        a run starts outdoors.
  - [x] **b. The outside level moves** (day and night), together with M4.11: the sky, the fog
        color and the outside level are one thing and must change together.
  - Pitfalls: a closed room has factor 0, so `light.floor` keeps its obstacles readable; closed
    rooms now depend on the 64 nearest lamps, so a far one can pop in as its lamps enter that
    set; one value per 12 m is coarse, finer zones need `kMaxBrightnessZones` above 16. With
    M4.4 the zone value becomes the ambient term instead of scaling the sun.
- [x] **M4.11 Sky**: procedural, no cubemap (six painted textures would clash with the palette).
  - [x] **a. Gradient sky.** A full-screen triangle in its own shader program
        (`sky.vert`/`sky.frag`), drawn first with the depth test off; color from the view ray's
        height: ground haze, horizon, zenith. No assets. Done when: `entrance`, `sky_walk` and
        the glass of `open_space` show sky, and fogged geometry melts into it.
  - Pitfalls: indoors the corridor's end fades to the horizon color, orange at dusk: decide
    whether that reads as haze. From `sky_walk` the camera looks down: the gradient continues
    below the horizon.
- [x] **M4.11b Skyline backdrop.** A picture on the horizon, read by the sky shader: what
      the glass walls and the window walls show, today only sky. First planned as low-poly
      towers from `kitgen.py` in a pass of their own, with a larger far plane and a parallax
      factor; a picture needs none of the three, and a city straight ahead of a straight run
      does not drift.
  - [x] **a. The picture and its mask** (Claude's). `docs/skyline/source.png`, a flat
        Bangkok skyline drawn by an image generator from the brief beside it: a far row of
        towers in gray, a near row of temples in black. `tools/skyline.py` makes
        `assets/images/skyline.bmp` of it, 2048 by 341: red is everything built, green the
        near row, blue the lit windows of the towers. A mask and not a painting, because
        the sky's colours change through the day. The strip is 90 degrees of horizon by 15
        up, its middle down the track, and its two ends meet.
  - [x] **b. The pass and the shader** (written by Claude on request, `sky.frag` included;
        tests too). `SkyPass` loads the mask on `kSkylineTextureUnit`, and `sky.frag` reads
        it by the ray: across by the angle round the vertical axis over 90 degrees, wrapped;
        up by the elevation over 15 degrees. The far row is half way from the horizon colour
        to the ground colour, the near row the ground colour a little darker, and both come
        out of the haze over the lowest fifth of the strip, where the scene's fog ends in the
        horizon colour. `engine::Sky::skylineLights` is how much the windows glow; it is a
        value of the sky's keyframes: 0 at noon, a quarter at dawn and dusk, 1 at midnight.
        **Done when** the skyline stands on the horizon at every hour of the day cycle, shows
        through the glass walls, has no seam where it repeats, and its windows come on at
        night.
- [x] **M4.12 Transparent glass** (`wall_glass`, `railing`, the turnstile flaps: the `glass`
      swatch; the `wall_window` pane is `screen_glow`, emissive, a separate decision).
      After M4.11: glass before sky only shows the clear color behind `open_space`'s twelve
      panels.
  - Alpha: the palette is 24-bit; the emissive mask uses only its red channel, so green
    carries opacity, written by `kitgen.py`. No new texture, no loader change.
  - Draw order: opaque first, then glass with blending on and depth writes off. `BlendFunc`
    and `DepthMask` are not in the GL loader yet.
  - Mixed meshes: `wall_glass` has opaque frames and a glass pane in one mesh. Either
    `kitgen.py` emits the glass faces last and the mesh knows two index ranges, or flagged
    meshes are drawn twice with a discard on each side of the alpha test.
  - Sorting: with one glass color and one alpha, layers composite the same in any order; no
    back-to-front sort at first.
  - Grazing angle: side walls are seen edge-on from the track; opacity rises as the view
    grazes the surface, so it reads as glass and not as a hole.
  - Fog: fog the color and leave alpha alone; at full fog the pane vanishes into the
    background. Shadows: glass stays out of the M4.4 shadow pass, and sun through windows
    comes for free.
      Done when: the sky is visible through `open_space`'s walls and a pane seen edge-on is
      not invisible.
- **M4.13 Multisampled window**: dropped on 2026-11-19. The scene reaches the window as one
  full-screen triangle and the interface smooths its own edges, so it would have smoothed the
  inspector's wireframes alone.
- **M4.14 HUD image**: dropped on 2026-11-13. A textured quad in the HUD pass, for a painted
  title or icons; the picture mode of M4.18a does it on an interface quad instead.
- [x] **M4.15 Runner v3 rig** (code yours; assets, tests and renders Claude's). The concept
      sheet's runner as fifteen rigid parts on nine meshes, already in the kit beside the v2
      parts: `runner_pelvis` (root), `runner_chest`, `runner_head`, `runner_upper_arm`,
      `runner_forearm`, `runner_hand`, `runner_thigh`, `runner_shin`, `runner_foot`. Each part's
      pivot is the joint it turns about, and every end that meets another part is a dome around
      the shared pivot, so a bent knee or elbow stays closed. Sockets are `attach` lines in
      kit.txt, each on its parent: pelvis `waist`, `hip_l`, `hip_r`; chest `neck`, `shoulder_l`,
      `shoulder_r`; upper arm `elbow`; forearm `wrist`; thigh `knee`; shin `ankle`. Hips stay
      0.80 m above the soles, so `kRootHeight` holds. Angle signs, about x with the part
      modelled facing +z: positive swings a hanging limb backward, bends the knee, leans the
      pelvis or chest forward; the elbow bends with negative angles. Reference poses (rest, run,
      passing, jump, slide) as joint angles: `RUNNER_POSES` in `tools/blender_render.py`, and
      `uv run tools/blender_render.py runner` renders them through the same matrices.
      - [x] **M4.15a Hierarchy.** `Part` grows to 15; a skeleton read from the six parents'
        sockets (`fromKit` prints which socket is missing); a joint pose struct (pelvis lean,
        chest lean and twist, head, and per side upper arm, arm spread, elbow, thigh, knee,
        foot) so a pose is data and two poses blend by lerping angles. `pose(feet)` walks the
        tree: each part is its parent's matrix times `T(socket) * R(joint)`, the root
        `T(feet + (0, 0.8 + bob, 0)) * Ry(180°) * Rx(pelvis)`. Claude then drops the v2 `char_*`
        parts from the kit and updates `test_runner`. **Done when** the all-zero pose stands
        with both soles on the floor (y = 0 within 1 cm) and the game draws the v3 runner.
      - [x] **M4.15b Run cycle with bends.** Curves of the distance-driven phase p, not one sine
        per limb: thigh `-A sin p` plus a forward bias; knee `K0 + K1 max(0, sin(p + φ))`, so it
        folds through the swing and is almost straight at contact; foot `-(thigh + knee)` while
        the foot is down, so the sole stays flat, then a toe-off kick; elbows held at about -75°
        with a small swing; arms opposite the legs. The body: bob at twice the step rate, lowest
        at contact (`cos 2p`); a forward lean (pelvis and chest, about 8° and 12°); pelvis yaw
        with the leading leg and the chest twisting against it; the head countering the lean so
        the gaze stays level. **Done when** it reads as a run at 8 m/s from the gameplay camera
        and the planted foot slips less than 5 cm per contact (Claude's test measures it in
        world space; `kStrideLength` is retuned to match).
      - [x] **M4.15c Easing and secondary motion.** The jump blend goes through smoothstep, not a
        straight line. A jump in four beats: a crouch on take-off (anticipation, about 0.08 s),
        the tuck rising to the apex, legs reaching down on the way down, and a landing squash
        (knees dip, hips drop 6 cm, back on a critically damped spring in about 0.15 s). A
        lane change rolls the chest into the turn by the lateral speed, and the head follows
        on a spring, so it lags and settles. One critically damped spring helper serves both
        (Claude tests it for frame-rate independence). **Done when** the landing and the lane
        change visibly settle instead of snapping, at 30, 60 and 144 fps alike.
      - **M4.15d Slide pose**: dropped with M4.8 on 2026-11-19. The `slide` reference pose
        stays in `RUNNER_POSES` and on the render sheet; the rig does not use it.
      - [x] **M4.15e Fall** (added 2026-11-13). A crash plays a fall instead of freezing the
        run pose. The runner is knocked back, never forward: the obstacle is ahead, the track
        behind is empty, and the chase camera looks from behind. Four keys as targets, like
        the jump's, on a clock of seconds since the hit: **impact** (the hips stop, the chest
        and the head go on), **recoil** (the arms up, the hips falling back), **seat** (the
        hips on the floor behind the feet, the hands back) and **slump** (the chest and the
        head hanging). The hips' drop accelerates and stops dead, and the `dip_` spring gives
        the bounce. The feet are held by `solveLeg`. New: `RunnerPose::shift` (hips behind
        the feet point), `RunnerMotion::crashed`, `RunnerRig::fallTime()`, and
        `Player::fall(deltaTime)` so a crash in the air comes down. `Game` updates the rig in
        GameOver. Once seated the runner keeps **breathing**: a clock of its own moves the
        chest, with the head a little behind it and the arms giving the chest's turn back so
        the hands stay on the floor. It starts as panting and calms down, so the clock is an
        accumulated phase, not rate times time. **Done when** a crash on the ground and a crash
        in the air both end seated on the floor, no part goes under the floor or ahead of the
        feet point at the hit, the fall is the same at 60 and 1000 steps per second, the
        seated runner still moves ten seconds later with its hips and feet fixed and its hands
        within 1 cm, and a retry stands up at once.
        Left for later: a crash that lands on top of an obstacle, and a trip forward over a
        hop.
- [x] **M4.16 Kitten v2 rig** (code yours; assets, tests and renders Claude's). The concept
      sheet's companion (black kitten, big ears, amber eyes, teal collar with a silver tag,
      cream socks, a question-mark tail) as eighteen rigid parts on twelve meshes, in the kit
      beside the v1 `cat_body`, `cat_head` and `cat_tail`: `kitten_hips` (root), `kitten_chest`,
      `kitten_head`, `kitten_upper_arm`, `kitten_forearm`, `kitten_front_paw`, `kitten_thigh`,
      `kitten_shank`, `kitten_hind_paw`, `kitten_tail_base`, `kitten_tail_mid`,
      `kitten_tail_tip`. Built like the runner v3: each part's pivot is the joint it turns
      about, and every end that meets another part is a dome around the shared pivot. Sockets,
      each on its parent: hips `waist`, `hip_l`, `hip_r`, `tail`; chest `neck`, `shoulder_l`,
      `shoulder_r`; upper arm `elbow`; forearm `wrist`; thigh `knee`; shank `hock`; tail base
      `mid`; tail mid `tip`. With every angle zero the legs hang straight and all four paws
      stand on the floor with the hip joints 0.22 m up (`kRootHeight` for the cat); the tail
      stands straight up. Angle signs, about x with the part modelled facing +z, as the
      runner's: positive swings a hanging leg backward, bends the hind knee (`shank`), pitches
      the hips or the chest nose-down, and tips a tail link forward over the back; the forearm
      bends with negative angles; the tail sweeps sideways about z at its root. Reference poses
      (stand, sit, and four gallop beats: reach, strike, gather, push) as joint angles:
      `CAT_POSES` in `tools/blender_render.py`, and `uv run tools/blender_render.py cat` renders
      them through the same matrices, each lowered until its lowest vertex meets the floor.
      - [x] **M4.16a Hierarchy.** `KittenRig::Part` grows from 3 to 18; `KittenSkeleton` reads
        the thirteen sockets (`fromKit` prints which one is missing, as the runner's does); a
        `KittenPose` struct (hips and chest pitch, head pitch and yaw, per side the three front and
        the three hind angles, the three tail links and the tail sweep) with a `lerp`, so a pose
        is data. `pose(feet, joints)` walks the tree: each part is its parent's matrix times
        `T(socket) * R(joint)`, the root `T(feet + (0, 0.22 + bob, 0)) * Ry(180°) * Rx(hips)`,
        the tail root `T(tail) * Rz(sweep) * Rx(base)`. The current motion carries over (bob,
        head nod, tail wag as the sweep, the lane lag). Claude then drops the v1 `cat_*` parts
        from the kit and updates `test_kitten`. **Done when** the all-zero pose stands with
        all four paws on the floor (y = 0 within 1 cm) and the game draws the kitten.
      - [x] **M4.16b Gallop.** The runner's method, four legs: each paw follows a path relative
        to the hips (planted: a line on the floor moving back at the ground speed; swing: the
        cubic arc), and `solveLeg` turns it into angles, upper arm and forearm to the wrist,
        thigh and shank to the hock, the paw angle undoing their sum while planted so it stays
        flat. A half-bound on one distance-driven phase: the front paws land a tenth of a
        cycle apart (lead, then trail), a gathered flight with all four paws under the belly,
        the hind pair landing almost together and pushing off, an extended flight. The spine
        does the work a cat's does: the chest pitch arches the back in the gather (about +20°)
        and stretches it in the reach (about -8°), the hips rock against it, the bob peaks in
        the flights, and the head takes both pitches back so the gaze stays level. The stride
        is its own constant, retuned by eye (start near 1.4 m). **Done when** it reads as a
        gallop beside the runner at 8 and 16 m/s from the gameplay camera, a planted paw slips
        less than 2 cm per contact, and no paw goes through the floor anywhere in the cycle
        (Claude's tests measure both in world space).
      - [x] **M4.16c Tail and turns** (after M4.15c, whose spring it reuses). Each tail link
        chases a target angle on the critically damped spring, the tip on a softer one than the
        base, so the tail lags and whips: the target is the pose's curl (the stand's question
        mark, base -30°, mid 40°, tip 55°; streamed back in the gallop) plus the spine's pitch
        rate, plus the lateral acceleration on the sweep. A lane change yaws the hips and chest
        toward the cat's lateral speed (the 80 ms lane lag already gives it one) and the head
        leads, turning toward the target lane first. The clock wag stays as a small idle sweep
        when the run stops. **Done when** a lane change and a gather visibly drag the tail and
        it settles without snapping, at 30, 60 and 144 fps alike.
      - [x] **M4.16d Sit** (optional). The menu and the game-over screen blend the stand into
        the `sit` reference pose (hips pitched -45°, hind legs folded, hip joints 0.09 m up,
        the tail laid along the floor) over about 0.3 s with smoothstep, and back when a run
        starts. **Done when** the menu shows the kitten sitting beside the standing runner,
        paws on the floor and rump within 1.5 cm of it.
- [x] **M4.17 Interface v2** (code yours; the font tool, the atlas, tests and docs Claude's).
      The three screens redrawn from the mockups in `docs/ui_menu.png`, `docs/ui_pause.png` and
      `docs/ui_game_over.png`: a dark panel on the left that fades into the scene, a condensed
      mixed-case font, a separator with an accent, labelled numbers, and two buttons with key
      chips. One accent per screen: teal on the menu and the pause, coral on game over. The
      scene stays visible on the right, so the fallen runner of M4.15e shows.
      - [x] **M4.17a Interface quads.** `Renderer::submitUi(const UiQuad&)`: a rectangle in
        canvas units with a fill that may blend from left to right, an outline, a corner
        radius and a 45 degree cut per corner. A new shader pair, `ui.vert` and `ui.frag`, on
        one shared unit quad, blended, in submit order. The shape's edge comes from a signed
        distance worked out per pixel in canvas units, so cuts and outlines do not stretch
        with the rectangle and the edge is smooth without multisampling. **Done when** a
        fading panel, a filled button with one cut corner, an outlined one and a rounded
        chip are sharp at 1280 x 720 and at 3840 x 2160, and `FrameStats` counts them.
      - [x] **M4.17b Text from a distance field.** `tools/fontgen.py` (Claude's) builds
        `assets/fonts/ui.bmp`, a distance-field atlas of ASCII 32 to 126, and `ui.txt`, one
        line per glyph with its atlas rectangle, bearings and advance. The font is Barlow
        Condensed, under the Open Font License, the nearest free match to the mockups; its
        license file ships beside the atlas. Engine: a linear filter on `Texture`, and a
        glyph mode on `UiQuad` that reads coverage from the atlas. Game: `Font` reads the
        metrics, measures a string and draws it left, centred or right. **Done when** the
        mockups' strings draw at 2 and at 16 canvas units, sharp at both, and a measured
        width is the drawn one.
      - [x] **M4.17c The three screens.** `game::screens` rewritten to the mockups: panel,
        title or heading, separator, the numbers with their labels (the coins too, and the
        best distance), two buttons with key chips. Anchored to the left edge; holds from
        4:3 to 21:9. The screens' post looks are retuned: the panel carries the text now, so
        the scene needs less dimming. **Done when** each screen beside its mockup at 16:9
        reads as the same design.
      - **M4.17d Run HUD in the new font** and **M4.17e Menu shot**: listed after this
        entry.
- [x] **M4.17d Run HUD in the new font** (yours; the removal's tools and tests Claude's). The
      run's meter after `docs/ui_hud.png`: a dark plate in the top right with two cut corners,
      the distance in cream with a small "m", a thin vertical rule, the coin mark and the
      coins in amber. All of it is interface quads and `engine::Font`; the digits sit in cells
      of one width, so the line holds still while it counts, and the plate grows to the left
      when a number gains a digit. The portrait and the bubble on the left of the mockup are
      M4.18. It is step c of the housekeeping in M4.19, because of what it lets go once
      nothing draws a glyph mesh:
      `game::Hud`, `Renderer::submitHud` with its list, its pass and `FrameStats::hudElements`,
      the 37 files of `assets/hud/`, `tools/digits.py` and `tests/test_hud.cpp`. The number
      clamp moves to one place: today `Hud::kMaxValue` and `screens::kMaxNumber` hold the same
      value. **Done when** a run shows both numbers in the interface font at 720p and at 4K,
      nothing in `src/` names `Hud`, and the frame has one pass fewer.
- [x] **M4.17e Menu shot** (written by Claude on request, tests included). On the menu the
      camera stands close, at eye level and 1.3 m to the left of the runner, looking down the
      track (`Game::menuCamera()`), so she stands in the right part of the picture, as in the
      mockup. She is turned round and waits: `RunnerPose::turn` turns the figure about its
      feet, by `RunnerRig::kMenuTurn`, 35 degrees short of facing the camera square, so she
      is seen three-quarter on and looks to the panel. `RunnerMotion::idle` lays an idle pose
      with a breath over the stand, the forearms up in front and the head down to the hands.
      The kitten faces the camera (`KittenPose::turn`) and sits in close at her feet
      (`kMenuOffsetX`, `kMenuOffsetZ`), back to its place beside her for the run. The menu takes the run's look, not the
      dark one of a screen. When the first run starts, the camera travels to the chase view
      and the two turn back on the transition's clock of M4.25, with no cut. A retry and a
      pause never show the shot. The placement is tuned for a 16:9 window.
- [x] **M4.18 Story: portraits and speech bubbles** (code yours; the atlas tool, the first
      draft of the lines, tests and docs Claude's). The runner is Mint, a 42 Bangkok student
      late for her evaluation. Her face and a speech bubble sit in the top left corner and
      comment on the run. No ending: the run never reaches the evaluation. The kitten is
      Norminet.
      - [x] **M4.18a Portraits.** `tools/portraits.py` (Claude's) packs the eight paintings in
        `docs/portraits/` into `assets/images/portraits.bmp`, the interface's picture atlas,
        four by two at 256 pixels: FOCUS, GRIN, OUCH, PANIC, SMUG, TEARY, WOW, YIKES.
        `UiSource::Picture` fills a quad from a cell of that atlas and keeps the
        quad's own edge, so the cut corners and the outline need no alpha channel and the
        24-bit loader is enough. `game::Face` (in `game/story/face.hpp` since M4.18c) and
        `faceCell` in `game/view/portraits.hpp` turn a face into its cell; `screens::drawFace` is one quad, the picture in a
        cut-corner frame outlined in the accent. **Done when** each face shows in a
        cut-corner frame.
      - [x] **M4.18b Bubble.** `screens::drawSpeech` draws Mint's corner: the framed face
        and, right of it, a bubble as wide as its text, with her name in the accent over the
        line in cream, one cut corner and a tail that points at the frame. The frame and the
        bubble take the screen's accent. The bubble is three shapes of the existing kind:
        the plate, a square cut to an arrow over the plate's left edge, and a patch over the
        arrow's inner outline; the engine did not change. One fixed line per screen for now:
        the pause has FOCUS and "Ready when you are.", game over TEARY and "I can beat
        that."; the menu's corner stays empty, as on its mockup. **Done when** the pause and
        game-over screens match their mockups' top left corner.
      - [x] **M4.18c Narrator.** `assets/story.txt`: one line per entry with its event, its
        face and its text, 40 lines over nine events. `game::Story` parses it whole or not at
        all, and `game::Narrator` picks a line when `Game` tells it what happened: the run
        starts, every 250 m, a row of three coins taken, the speed ramp passing a third, the
        crash, a new best, the pause, the menu; a near miss has its lines and waits for
        M4.18d. A run's line stays three seconds and four of silence follow; the start and a
        milestone always speak, the smaller events only into silence. A screen's line lies
        over the run's until the screen goes. The pick is a function of the seed, the event
        and how often it was picked, never an event's last line again, so a seed replays its
        lines and a pause changes none. `GameView` draws `game.speech()` with
        `screens::drawSpeech`, at one size on a screen and in a run. **Done when** a run
        shows a line at its start, at a milestone and at the crash, and two runs of one seed
        show the same lines.
      - [x] **M4.18d Near miss** (with M4.24). The narrator's `Near` event is raised by a
        stumble: a hit from above that the run survives. It was first planned as an obstacle
        passed in the next lane or cleared with little to spare; a hit the player feels is
        the better moment for a line. Like the coins' line it is dropped while another line
        is up or the silence after one runs. **Done when** a scripted jump that lands on a hurdle shows a near
        line once, and a clean jump over the same hurdle shows none.
> **2026-11-13 note (M4.18, the look):** the eight faces are the user's final paintings, sent
> the same day, 1024 pixels each, opaque with a flat background that carries the mood. They
> replace the eight sprites of the first concept. The bubble is the mockups' dark panel with
> an accent outline, not the white "logo cut" panel chosen earlier.

- [x] **M4.19 Housekeeping** (the audit of 2026-11-15; like M2.11 and M2.12 before M3). No
      new behaviour: what the last ten steps left stale, doubled or dead. In this order.
      - [x] **a. Docs** (Claude's). The dated notes of finished steps move to
        `docs/HISTORY.md`; this file keeps the plan lines and what is open. The top sections,
        the open entries and the appendix are brought up to the code; parents whose only
        open children were optional are ticked and those children listed on their own.
        `README.md`, `assets/README.md`, `tools/README.md` and `CLAUDE.md` follow.
      - [x] **b. Stale comments and dead bits in `src/`** (yours). Comments: the renderer's
        `create`, `beginFrame` and `endFrame` (no ui shader, font atlas or interface pass,
        "three lists"); "reserved for the M3.8 orbit walk" on `OrbitCamera` and `MouseState`;
        "obstacle-free pick share" on `DifficultyTuning`; `parseChunk` without `ramp` and
        `daylightFactor`; `Kit::parseKit` without `obstacle`; the R key in `tuning.txt`.
        Dead: `Key::R` in the enum, the key map and three backends; `Generator::kOutdoorTag`
        while `obstacles.cpp` spells `"outdoor"`, and `"kit"` as a literal in three places:
        one home for the tag names; `Renderer::setLight`, never called. Used by tests only,
        keep or drop: `toonRamp` with its five constants, `math::transformDirection`,
        `cellGlyph`, `Kit::attachments`, `Generator::producedChunks`. Six constants written
        `= x` where the rest is `{x}`. **Done when** each is fixed or kept on purpose.
      - [x] **c. M4.17d**, then the removal it allows. See that entry.
      - [x] **d. Test support** (Claude's; after c, so nothing about to go is tidied). The
        approximate matchers, three copies, into `support/approx.hpp`; the uniform name
        table, three copies, into `support/uniforms.hpp`; the shipped kit, tuning, font and
        renderer loaders, in eight files, into `support/assets.hpp` and
        `support/game_assets.hpp`, with the chunk-against-kit resolver; the rig helpers, two
        copies, into `support/rig.hpp`. `test_game.cpp` split in four along its banners (the
        run, render, states, time) and `test_renderer.cpp` in three (the lists, the
        interface, the passes) once its fake had moved to `support/renderer_fake.hpp`. Tags
        as `[layer][topic]`. The three hand-rolled temp directories use
        `support/temp_dir.hpp`. Stale titles and comments fixed.
      - [x] **e. Tools and CI** (Claude's). A real freshness check: `tools/assets.py` runs
        every generator and compares the result with the tree, bytes for text and pixels for
        images, and names a file no generator writes any more; CI's lint job runs its
        `--check`. Before it, `--check` validated the grammar of what was there and compared
        nothing. `make assets` runs the generators in order, `make lint` what the lint job
        checks, `make tidy` clang-tidy over the debug build. `kitgen.py` is a thin entry
        script over `kit_core.py` and five piece modules, `kit_base.py` holding the v0.1
        pieces, with no late imports; `common.py` holds what several tools spelled out.
        clang-format covers `tests/support`. A tidy finding fails the build that runs it
        (`cmake/tidy.cmake`). Dead and gone: `S()`, `cbox()`, the `chunks` entry of the isort
        list. Kept: four swatches no mesh uses, since dropping them moves `kit.json` and the
        palette image.
      - [x] **f. Parsers and `Game::render`** (yours; some bodies Claude's on request). Done
        on 2026-11-15 and 16. The parsers: an error about the whole file reads `<file>:
        <message>` in the kit, the chunks, the OBJ loader and the font; one `atLineEnd` in
        `parsing.hpp` for the four spellings of the extra-token check; `parseNumber` refuses
        `inf` and `nan`, which only the font did; the texture units 0 to 4 are named
        constants, and the post pass binds the scene's two textures through `RenderTarget`;
        `solveLeg` lives in `game/rig/leg.hpp`, so the kitten no longer includes the runner; the
        plain types of `renderer.hpp` are `frame_stats.hpp`, `scene.hpp` and `ui_quad.hpp`, so
        `sky.hpp`, `frame_reporter.hpp` and `font.hpp` stopped including the renderer;
        `Game::render` is seven calls over five private helpers, and whoever owns a mesh
        submits it: the game every kit mesh, the pops included, the inspector its wireframe
        cube; `Kit::parse` and `Kit::load` are static factories that return a whole kit or
        none, `ChunkLibrary::loadDirectory` is one too, and both types are move-only; one name
        per thing: `Player` is the body the simulation moves, the figure drawn on it is
        `RunnerRig` with `RunnerPose`, `RunnerSkeleton` and `RunnerMotion` in
        `game/rig/runner.hpp`, and the kitten is `KittenRig`, `KittenMotion`, `KittenPose`,
        `KittenSidePose`, `KittenSkeleton` and `KittenTargets` in `game/rig/kitten.hpp`,
        where it was Character, Companion and Cat.

- [x] **M4.20 GameView** (written by Claude on request, tests included). No new behaviour.
      `Game` did four jobs: it owned the assets, simulated a run, ran the state machine and
      presented a frame. The fourth left for `game::GameView` in `game/view/game_view.hpp`, which
      owns what only drawing reads, the `MeshRegistry`, the interface font and the cube of the
      collider boxes, and holds what a frame looks like: the fog range, the three post settings
      with `postOf`, the light gathering. `view.render(game, renderer, alpha)` reads the game through its public const
      interface and never changes it; `Game` gained the getters that read needs (`feet(alpha)`,
      the two rigs, the kit, the light tuning, `wholeMeters`) and lost `render`, its five
      helpers and every name above. The camera stays: `update` computes it and `beginFrame`
      needs it before the view runs. The inspector stays in `Game` as state, the slot, the
      orbit and the switch of the boxes; its cube and its `render` are the view's, so `Game`
      makes no GL object and needs no context. **Done when** `game.hpp` reaches no mesh, font,
      post setting or renderer header, main draws through the view, and the render tests pass
      with their assertions moved, not changed.

- [x] **M4.21 Renderer in passes** (written by Claude on request, tests included). No new
      behaviour. `Renderer` held everything five passes need in one flat list of 27 members.
      Now it owns the frame, the off-screen target, the order of the passes and the counters,
      and four classes in `engine/render/passes/` each own their shader, textures and list:
      `SkyPass`, `ObjectPass` (the lit list and the wireframes, one shader), `PostPass` and
      `UiPass`. What they share is one `FrameView` that `beginFrame` fills, and the texture
      units in one header. The look of a frame is one value, `engine::Atmosphere` in
      `scene.hpp` (sky, fog, light direction, post settings), set by `setAtmosphere` where
      there were `setSky`, `setFog`, `setPost` and `setLightDirection`; the zones and the
      point lights keep their setters. `kNoFog` and `kDefaultLightDirection` moved to
      `scene.hpp` with it. The rest of the public interface is as it was, the constants now
      naming the passes' own. **Done when** the three renderer test files pass with no
      assertion changed and the GL calls of a frame are in the same order.

- [x] **M4.22 Source directories** (done by Claude on request). A pure move, no declaration
      or body changed. `src/engine` had 20 units in one folder and `src/game` 23. Now
      `engine/` is `gl/`, `math/`, `io/`, `time/`, `data/`, `gpu/` and `render/` with
      `render/passes/`, and `game/` is `world/`, `play/`, `rig/` and `view/` under `game`,
      `tuning` and `inspector`; the file lists are in the repository layout above. Each
      folder includes only from the ones before it. Includes stay rooted at `src/`:
      `engine/render/renderer.hpp`, `game/world/chunk.hpp`. Both libraries are one CMake
      target each, as before. The one include the layout showed going the wrong way, the
      game reading the screens' number cap, is gone: the game has `Game::kMaxMeters`.
      **Done when** git shows the files as renames, no old include path is left, and the
      build, the 45 suites, the lint and the whole-tree tidy pass.

- [x] **M4.23 Coins in lines and arcs** (written by Claude on request, tests and assets
      included). **Coins only:** `thai_tea`, `thai_flower` and `royal_emblem` left the kit
      (91 meshes) with `CollectibleKind` and its tables; the score is the coins taken.
      **Lines:** `CollectibleField` walks the track a cell at a time, in a line or in a gap,
      and that trail lives across slots: 8 to 24 coins a metre apart, then 4 to 14 free
      cells. **Arcs:** a coin near a `Hop` or a `Hurdle` of its lane is lifted by the jump's
      own parabola centred on the obstacle (`liftAt`), so the jump that clears it takes the
      arc; the coin right over the obstacle is its `apex`, which only a jump reaches, and
      taking it is the narrator's `coins` event now. **Diagonals:** a line changes to the
      next lane along the lane change's own ease curve (`shiftRemaining`), three cells at 8 m/s
      and five at 16, to pass a `Dodge` ahead and now and then by choice; both lanes must be
      free for the shift and no arc may reach it. A line ends two cells before a `Dodge`
      it cannot pass. `Game` hands the spawner a `RunShape` (speed, jump, lane ease), and a
      slot gets its coins once the slot after it exists. The lengths are constants of
      `CollectibleField`. **The pop:** a taken coin travels with the runner and, in 0.25 s,
      climbs 1.5 m spinning and shrinks away as it climbs. **Done when** a run shows unbroken lines that rise over hops and
      hurdles; a scripted jump timed for a hurdle takes its whole arc at the base speed and
      at the top speed, and a scripted lane change every coin of a diagonal; no coin lies
      inside an obstacle's box or over a `Dodge` cell; and no other pickup exists.
- [x] **M4.24 Stumble: a hit from above slows the run** (written by Claude on request,
      tests included). A hit is one of two kinds, told apart once, at the first contact.
      **From above** is a stumble: the player is in the air, the obstacle is a `Hop` or a
      `Hurdle`, and the bottom of the player's box is at most `Stumble::kDepth` 0.3 m under
      its top. The run goes on and three things show it. The player bounces off the top, at
      `kBounce` half of a jump's takeoff speed. The obstacle is `spent`: it never hits again
      and tips over away from the player, flat in `kTipTime` 0.3 s. And the run's speed
      eases down to `kSpeed` 0.6 of the curve's in `kDrop` 0.12 s and back up over
      `kRecovery` 1.2 s, with no step in it. **Anything else** is a
      crash: on the ground, deeper under the top, a `Dodge` by its name, a side clip judged
      by its height like any hit, and a second hit from above while the first still wears
      off. `Game` keeps two speeds: the curve's, which the obstacle rows are spaced for and
      the coin arcs shaped for, and the run's, which only moves the player. Ghost mode
      ignores both kinds. The runner shows the bounce with its jump pose; a stumble pose of
      its own on the rig can follow as a step.
      **Done when** a scripted jump that comes down on a hurdle stumbles (the run goes on,
      the speed drops and is back within the recovery time) while the same hurdle met
      head-on ends the run; a `Dodge` always ends it; and ghost mode ignores both.

- [x] **M4.25 Screen transitions: the look, the interface and the keys** (written by
      Claude on request, tests included). Two entries in one since 2026-11-19: the crash
      cooldown this number first was, and the fade of M4.6e, widened to the interface. A
      change of state is no longer a cut, and while it runs the screen's keys do nothing.
      That is the cooldown: a jump pressed a moment too late lands in the transition and
      retries nothing.
  - [x] **a. The transition and the keys.** `Game` keeps the state it came from
        (`previousState()`) and how far the change has come (`transition()`, 0 to 1 over
        `kScreenTime`, a quarter of a second), advanced by `update` in every state and under
        the orbit walk. On game over it waits at 0 until the runner's seat has landed
        (`RunnerRig::kSeatTime`, later when the crash was in the air), so the fall is seen
        before the screen comes: about two thirds of a second in all. Confirm, back and
        resume are read only once `screenReady()`; a press before that is dropped, not
        kept. The run's own keys always work. A change back before the first has arrived
        goes on from where it stood. A fresh game starts arrived.
        **Done when** a confirm on every step of a game over's transition starts nothing
        before the screen is up and then exactly one run; the same for Q; a crash in the
        air waits for the landing; and a jump on the step after a resume still jumps.
  - [x] **b. The look blends.** `engine::mix` of two `PostSettings`, field by field and
        exact at both ends, and `GameView` shows the look of the state it came from blended
        into `postOf(state)` by the transition, eased. The inspect mode still snaps to
        neutral: it is a tool, not a screen. **Done when** pause, resume, game over and
        retry each blend, and a test sees settings between the two looks on the steps after
        a change.
  - [x] **c. The interface slides.** The panel comes in from the left edge it hangs from
        (`kPanelSlide`) and the run hud down from the top (`kRunSlide`), each by an offset
        the renderer adds to the quads submitted after it (`Renderer::setUiOffset`); the
        screen that goes slides out the same way. A slide and not a fade: the panel's two
        parts and the bubble's plate and tail overlap, and two blends would show as seams.
        On a retry the game-over panel cuts: its numbers are the old run's, and the track
        under it changes in the same step. Mint's corner stays where it is. **Done when**
        each change of screen shows the panel on the way in or out on the steps between,
        and a test finds its quads between the two ends.
- [x] **M4.26 Housekeeping, the last round** (the audit of 2026-11-19; fixed by Claude on
      request, the shaders included). No behaviour changes: the seeded layouts, the poses
      and the picture are what they were.
  - [x] **a. One copy of what was written twice.** `engine::fail` and
        `engine::loadTextFile`/`loadFile` replace ten and nine copies. The three backends
        share `platform::InputTracker`, and `Platform::assetRoot` is gone:
        `platform::fs::assetRoot` was all it called. Both rigs take a foot's path from
        `strideAt` in `rig/leg.hpp` and a socket from `Kit::socket`. `RenderTarget` builds
        its three textures with one helper.
  - [x] **b. Siblings alike.** `ObstacleField::tick(deltaTime, playerZ)` does what `tick`
        and `settle` did. The coin's pickup radius is the kit's `sphere`, read by
        `CollectibleField::create`; `kRadius` is gone. The cell index is `cell` and a
        slot has `LaneOccupancy::kCells` of them. `RunnerSidePose` beside `KittenSidePose`,
        `KittenRig::kMenuTurn` beside the runner's. The view's frame steps are all free
        functions over `FrameLights`.
  - [x] **c. Long functions cut where they did two jobs.** `Game::travel`, `fillAhead` and
        `poseForMenu`; `RunnerRig::advanceFall`, and `runner.cpp` in the order `joints()`
        blends: run, jump, wait, fall. `Track::update` holds what `advance` held.
  - [x] **d. Shaders.** `post.frag` reads through `viewZAt` and `normalAt` alike and draws
        its two lines from `depthEdge` and `creaseEdge`; `objects.frag` names the fog's
        `visible` share; `ui.frag` names its three sources; the array sizes are named
        constants; `uInverseViewProjectionMatrix` carries the suffix the other matrices have.
  - [x] **e. Comments and names true to the code**, and the small breaks of the
        conventions. `GameView::kPausePost` is the pause's look, which is what it was.
  - Left as they are, with the reason in the history: the two spawners' slot walks,
    `setVec3` through `glUniform3f`, the passes' GL state contracts, the test-only
    accessors.
      Done when: the build, the 56 suites, the lint and clang-tidy 21 on every changed file
      that builds on macOS. The Win32 backend was not compiled: CI is out since 2026-11-19.

Concepts: shadow-map fitting and bias, instanced attributes and divisors, FBO completeness,
accumulator + render interpolation.

## M5 — Packaging and release

- [ ] **M5.1 macOS**: `MACOSX_BUNDLE`, `Info.plist` (`NSHighResolutionCapable`), assets in
      `Contents/Resources`, ad-hoc `codesign --force --deep -s -`; universal binary if cluster
      Macs are Intel.
- [ ] **M5.2 Windows**: `WIN32_EXECUTABLE` (`/ENTRY:mainCRTStartup`), `/MT`, zip with assets;
      test on a clean VM.
- [ ] **M5.3 Linux**: tarball + `run.sh`, optional AppImage; document XWayland.
- [ ] **M5.4 CI release job** on `v*` tags. _Claude Code may write._
- [ ] **M5.5 README for the evaluation**: build per OS, controls, bonuses, asset pipeline,
      platform layer design, screenshots.
- [ ] **M5.6 Optional Wayland backend** (xdg-shell via `wayland-scanner`, `wl_egl_window` + EGL
      4.1 core, xkbcommon, frame callbacks); chosen when `WAYLAND_DISPLAY` is set. Only after M4.

## Risks and platform gotchas

| Risk                      | Where it bites                                                               | Mitigation                                                         |
| ------------------------- | ---------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| GL 4.1 ceiling on macOS   | Compute, `glBufferStorage`, debug callback, `layout(binding=)`               | `GL_CHECK`; bind units with `glUniform1i`                          |
| Native backends cost time | M0 is three OS APIs                                                          | Mac → X11 → Win32; stub backend keeps `main.cpp` compiling         |
| Windows context creation  | Pixel format set once; ARB entry points need a legacy context                | Dummy window (M0.6)                                                |
| Windows GL loading        | `wglGetProcAddress` null for GL 1.1                                          | Fall back to `GetProcAddress(opengl32.dll)`                        |
| macOS GL deprecated       | Warnings, no new features                                                    | `GL_SILENCE_DEPRECATION`; Metal backend is a later project         |
| HiDPI                     | Retina, Windows scaling                                                      | Always use framebuffer size for viewport/aspect                    |
| Linux VM GPU              | Parallels may not expose 4.1 core                                            | `LIBGL_ALWAYS_SOFTWARE=1`; test speed on cluster                   |
| Wayland-only desktops     | No XWayland                                                                  | Document, or M5.6                                                  |
| X11 autorepeat            | Release/press pairs                                                          | `XkbSetDetectableAutoRepeat`                                       |
| Asset path                | IDE vs bundle vs `build/`                                                    | Exe-relative `assetRoot()`, never cwd                              |
| MSVC strictness           | `/permissive-`, `min/max` macros                                             | Build on Windows at every gate; `NOMINMAX`                         |
| Float precision           | z < −1000                                                                    | Origin rebasing (M4.5)                                             |
| Scope creep               | Bonuses before mandatory                                                     | M2.10 is a hard gate                                               |
| Time                      | Beside a job                                                                 | M0–M2 are the degree; M3 portfolio; M4–M5 extras                   |
| Windows macros            | `far`, `near` and friends reach any file that includes `glcorearb.h`         | Never use them as identifiers; `WIN32_LEAN_AND_MEAN`, `NOMINMAX`   |
| Lint is not a gate        | clang-tidy runs only in the Windows build; its findings are warnings         | Run clang-tidy 21 locally; read the green Windows log after a push |
| MSVC's STL differs        | Checked iterators are costly to copy; parameters are named `_Left`, `_Right` | Take iterators by `const auto&`; only the Windows log shows these  |

**Debugging toolkit**: macOS — Xcode Capture GPU Workload, Instruments. Windows — RenderDoc,
VS graphics diagnostics. Linux — RenderDoc, apitrace, `MESA_DEBUG=1`, `LIBGL_DEBUG=verbose`,
ASan/UBSan (`linux-asan`). Everywhere — `GL_CHECK`, shader and tuning hot reload, F1 inspect
(the run pauses, the camera orbits one slot, collider wireframes on or off), the seeded run log
with `--seed N` to replay it, `--ghost` to run through obstacles, the stats line.

## Appendix — subject checklist (42run v4.0) for the M2.10 gate

Mandatory elements:

- [x] A set with a cool perspective — `Camera` + `math::perspective` (M1.2/M1.6), runner camera at `(0, 2.5, z+3)` looking down the track (M2.2)
- [x] A set that moves forward to give an impression of movement — the player's z advances at `speed(distance)`, the `Track` ring recycles chunks ahead (M2.3, M2.9)
- [x] A randomly generated set from a limited number of 3D elements and obstacles glued together — seeded `Generator` over `.chunk` prefabs built from kit pieces (M2.4, M2.5)
- [x] A set inspired by the architectural elements of the campus — the 42 Bangkok kit: 91 meshes and twelve chunk prefabs (`entrance`, `straight`, `desk_area`, `open_space`, `narrow_corridor`, `thai_area`, `sky_walk`, `stairs`, `stairs_down`, and from the campus photos `food_arcade`, `parking`, `gate_lobby`), the only set the game plays on since M3.2; glass walls, the sky and daylight per room in M4.10 to M4.12. The M3.8 art pass is still open
- [x] A character in the foreground that can move laterally and jump — `Player`: eased lane changes, derived-gravity jump (M2.2); a rigged runner in place of the box since M3.3
- [x] Obstacles to avoid and to jump over, otherwise the game stops — AABB test of the player box against the spawned obstacles (`ObstacleField::hit`), `endRun()` on a hit, Space retries (M2.6, M2.7, M3.6, M4.7, M4.17c)
- [x] A distance meter — `screens::drawRunHud`, a plate of interface quads in the top-right corner with the distance and the coins (M2.8, M4.17d); the screens show it too (M4.17c)

Technical constraints:

- [x] Binary is called `42run`, produced by a compilation mechanism (Makefile-like) — CMake presets plus a `Makefile` wrapper (`make`, `make test`, `make run`, `make re`)
- [x] Modern OpenGL ≥ 4.0 with shaders — 4.1 core profile on all three OSes, `#version 410 core` (M0, M1.3)
- [x] Meshes created or loaded by own code — own OBJ parser (`engine/obj.*`), procedural unit cube, unit quad and full-screen triangle (M1.5, M2.6, M4.6, M4.17a)
- [x] Own shaders — `assets/shaders/objects.vert|frag` (Lambert + toon ramp, point lights, fog, glass alpha) `sky.vert|frag`, `post.vert|frag` and `ui.vert|frag`, hot reload (M1.3, M1.8, M3.7, M4.1, M4.6, M4.11, M4.12, M4.17)
- [x] OpenGL API used directly, no library on top of it — own function loader (`engine/gl/`), every call through it, no glad/GLEW (M1.1)
- [x] Own transformation matrices — `math::Mat4`, `translate/rotate/scale/perspective/orthographic/lookAt/inverse` (M1.2)
- [x] Windowing/events library only (here: none — native OS APIs) — Cocoa, Win32, X11/GLX backends in `src/platform/` (M0)
- [x] No gameplay library — collision, generator, track, player are all in `src/game/`
- [x] Image loading: only single-format libraries (here: own BMP loader) — `engine/bmp.*` (M1.7)
- [x] Playable on the cluster computers — macOS native build; Linux X11/GLX build smoke-tested in CI under llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`, 4.1 core); verify on a cluster iMac before the defence

Bonus is only evaluated if the mandatory part is perfect.
