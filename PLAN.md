# 42run Implementation Plan

Oct 16, 2026 · Artem Forkunov

A C++20 / OpenGL 4.1 endless runner for 42 Bangkok, built in five milestones so that a
defensible mandatory submission exists by the end of M2. The game layer is written once;
the platform layer is hand-written per OS (Cocoa on macOS, Win32 on Windows, X11 on Linux)
— no GLFW, no SDL. Educational project: you write the code; Claude Code explains, reviews
and scaffolds glue only.

## Where it stands (2026-11-12)

- **M0 to M2** are done and tagged `v0.2-mandatory`: three native backends, the GL loader, the
  math, shaders, meshes, textures, and a complete runner on colored cubes.
- **M3** is done but for the art pass. The game plays on the 42 Bangkok kit: 94 meshes, 12
  chunk prefabs, a rigged runner with a cat, collectibles, obstacles in three classes spawned
  in patterns from `assets/tuning.txt`, lamps and screens as point lights, on scenery and on
  obstacles alike. Open: M3.8.
- **M4** has distance fog, the fixed 120 Hz step, origin rebasing, the menu, pause and
  game-over screens, daylight per room, the gradient sky with a day cycle, blended glass, and
  a post-process pass, the jointed runner and the jointed kitten. Open: M4.3, M4.4, M4.8,
  M4.9, M4.11b, M4.15d (the runner's slide pose), M4.17 (the interface from the mockups) and
  M4.18 (the story: portraits and speech bubbles).
- **M5** has not started.
- 40 test suites. CI builds and tests with GCC on Linux, MSVC on Windows (with clang-tidy) and
  AppleClang on macOS, and runs a lint job.

> **2026-11-12 note (revision):** this section and "What is next" are new. The sections from
> "How to use this plan" to "Build system" were rewritten to the code as built: who writes
> what, the fixed decisions, the layout, the platform interface and the main loop. The October
> text is in git history at `d4b55b6`. Every milestone entry and dated note below is unchanged
> history, except the open entries, whose text was brought up to date.

## What is next

In this order. Each line is the short form; the full entry sits under its milestone.

1. **M4.18a Portraits** (atlas tool Claude's, the rest yours). The eight faces of Mint.
2. **M4.18b Bubble** (yours). The framed face and its speech bubble, top left.
3. **M4.18c Narrator** (yours; `story.txt` Claude's first draft). Lines picked by what happens
   in the run.
4. **M4.8 Slide** (yours; the `duct` asset is Claude's). The fourth obstacle class, on the
   enum M3.12 left behind. Done when a slide pattern is passable only by sliding. The pattern
   set holds 15 of `kMaxPatterns` 16, so the slide rows need that constant raised.
5. **M4.15d Runner v3, the slide pose** (yours). The hierarchy, the run cycle, the jump, the
   dips and the lean are done (M4.15a to c). The slide pose closes the rig once M4.8 is in.
6. **M4.6d Post keys in the tuning file** (parser lines yours, the rest Claude's, small). The
   run's look and the outline become `post.*` keys, so they are tuned with the game running.
7. **M3.8 Art pass** (both). Walk the 12 chunks in the inspect mode and fix what shows. The
   list is under the entry. It comes after the slide so the walk sees every obstacle class.
8. **M4.3 Instanced rendering** (yours). 948 draw calls for 96 distinct meshes today.
9. **M4.4 Shadow map** (yours). Glass stays out of it, so sun reaches through windows.
10. **M4.11b Skyline** (assets Claude's, pass yours). Gives the window walls something to show.
11. **M4.13 Multisampled window** (yours, small). Smooth edges for the HUD glyphs.
12. **M4.6e Fade between looks** (yours, small). No hard cut when a screen comes or goes.
13. **M5 Packaging**, then the evaluation README.

Optional, in no order, each only if wanted: **M4.9 Sound**, **M4.6f Outline from normals**
(creases the depth line misses), **M4.17d Run HUD in the new font**, **M4.17e Menu shot** (the
runner facing the player beside the panel). M4.14 is absorbed by M4.18a.

Why this order: the interface and the story were asked for first, and the story's bubble
needs the interface's quads and text. Then the slide finishes the obstacle taxonomy. The kitten comes after the runner's
rig, whose leg solver and spring it reuses. The post keys come before the art
pass because that pass is where the look and the pattern set get tuned by play. Instancing
comes before shadows, which double the draw calls it removes. The two small polish steps
wait until the picture is otherwise final.

## How to use this plan with Claude Code

Every step is sized for one sitting and ends with a **done when** check you can run yourself.
You type the game, engine and platform code; Claude Code is a tutor and reviewer, not an author.

**Claude Code writes:** the build glue (`CMakeLists.txt`, `CMakePresets.json`, the CI workflow,
the lint configs), every test (Catch2, one `tests/test_<topic>.cpp` per step), the Python asset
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

Tick the boxes as you go; add a dated note under a milestone when you deviate from it.

## Fixed decisions

| Decision                 | Choice                                                                                                                            | Why                                                                                   |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Language / standard      | C++20, `-Wall -Wextra -Werror` (`/W4 /WX` on MSVC); Objective-C++ for the macOS backend only                                      | Warnings-as-errors keeps three compilers honest                                       |
| Graphics API             | OpenGL **4.1 core** on all three OSes                                                                                             | macOS ceiling, satisfies the subject's ≥ 4.0; no compute, no `glDebugMessageCallback` |
| GL function loading      | Hand-written loader (`engine/gl/gl.hpp`: an X-macro table of the 54 entry points in use) fed by each backend's `glGetProcAddress` | Keeps the "direct OpenGL" rule unambiguous; no glad/GLEW                              |
| Window / input / context | Native OS APIs, written by you: Cocoa + NSOpenGLContext, Win32 + WGL, Xlib + GLX; Wayland + EGL optional later                    | No window library at all; real OS code, strong portfolio material                     |
| Build                    | CMake ≥ 3.25 + `CMakePresets.json`, system libraries only (no FetchContent)                                                       | One command per OS, works in CI                                                       |
| Math                     | Own `vec2/vec3/vec4/mat4` header, column-major, unit-tested                                                                       | Subject requires own matrices; tests catch the transpose bug early                    |
| Mesh format              | OBJ (triangulated, `v/vt/vn`), own parser; faces after `usemtl glass` are drawn blended                                           | The asset kit already exports it                                                      |
| Texture format           | 24-bit uncompressed **BMP**, own loader: the palette and a mask (red emissive, green opacity)                                     | PNG needs inflate; the palette is 128×96 px                                           |
| Chunk data               | Own line-based `.chunk` text format converted from `chunks.json` by Python                                                        | Avoids a JSON library in C++                                                          |
| HUD text                 | Glyph meshes (digits, `m`, 26 capitals; `tools/digits.py`) in an orthographic pass                                                | No font library; reuses the mesh pipeline                                             |
| Assets at runtime        | `assets/` copied next to the binary; path resolved relative to the executable                                                     | Same code on all OSes, incl. the `.app` bundle                                        |
| Time step                | Fixed 120 Hz update (`engine::FixedStep`); render blends the last two steps                                                       | The same run at any frame rate; a seed replays exactly                                |
| Tuning                   | `assets/tuning.txt`, own `section.key value` lines, reloaded on save                                                              | Balance without a rebuild; the obstacle patterns are data                             |
| Tests                    | Catch2 v3 amalgamation vendored in `third_party/catch2`, tests only; a fake GL table                                              | No package manager; the renderer is tested without a context                          |

**Conventions** (match `assets/README.md`): metres, Y up, right-handed, CCW front faces,
track runs toward −Z, lanes at x = −2/0/+2, chunk length 12 m, floor top at y = 0, ceiling at
y = 3, props modelled facing +Z, runner root rotated 180°.

## Architecture

Dependencies point one way: **game → engine → platform → OS**.

- `game/` — the run: player, track, chunks and the kit, generator, the obstacle and
  collectible fields on a lane grid, HUD and screens, the runner's and the cat's rigs, sky and
  daylight, tuning, the inspect mode. `Game::update(dt, input)` at the fixed step and
  `Game::render(renderer, alpha)`; sees only engine headers.
- `engine/` — GL loader, vec/mat4, shader with hot reload, mesh + OBJ, texture + BMP, camera,
  the renderer (sky, opaque, glass, wireframe and HUD passes), fixed step, frame timer, file
  watch, text parsing. Every GL call goes through `gl.hpp`; no window, no input.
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
├─ assets/           models/*.obj, hud/*.obj, images/*.bmp, chunks/*.chunk, kit.txt, tuning.txt,
│                    shaders/{objects,sky}.{vert,frag}; kit.json and chunks.json are the
│                    tooling's sources, palette.png and the mask PNG its images
├─ tools/            kitgen.py (+ kit_concept.py, kit_campus.py), digits.py, json2kit.py,
│                    json2chunk.py, png2bmp.py, preview.py, blender_check.py, blender_render.py
├─ third_party/      KHR/ GL/ (Khronos spec headers), catch2/ (tests only)
├─ src/
│  ├─ platform/      platform.hpp, cocoa/platform_cocoa.mm, win32/platform_win32.cpp,
│  │                 x11/platform_x11.cpp, stub/platform_stub.cpp, fs/{fs.hpp,fs_posix,fs_win}
│  ├─ engine/        gl/{gl.hpp,gl.cpp}, math/{vec,mat4,transform,constants}.hpp, shader, mesh,
│  │                 mesh_data, obj, bmp, image, texture, camera, renderer, primitives,
│  │                 lighting, fixed_step, frame_timer, file_watch, io, parsing
│  ├─ game/          game, player, track, chunk, kit, mesh_registry, generator, lanes,
│  │                 lane_occupancy, pattern, obstacles, collectibles, aabb, difficulty, tuning,
│  │                 character, companion, hud, screens, sky, daylight, inspector, input
│  ├─ app/           options, frame_reporter, best_distance
│  └─ main.cpp
├─ tests/            test_<topic>.cpp, 40 suites; support/ (fake GL, temp dir, stderr capture,
│                    allocation counter); fixtures/
├─ docs/             the concept image the kit was built from
└─ .github/workflows/ci.yml
```

> **2026-10-24 note (layout):** `src/engine/` was flattened: only `gl/` and `math/` keep a
> subdirectory (a real group with its own namespace); every other header/source pair sits at the engine
> root (`engine/shader.hpp`, `engine/renderer.hpp`, ...). Rule: a subdirectory needs three or more related
> files or its own namespace. Dated notes written before this use the old `engine/<name>/<name>.hpp` paths.

### Platform interface

```cpp
// src/platform/platform.hpp, condensed
namespace platform {

struct Dimension { int width{0}; int height{0}; };                    // pixels
struct WindowDesc { Dimension dimension{1280, 720}; const char* title{"42run"}; bool vsync{true}; };

enum class Key : std::uint8_t { Left, Right, Up, Down, Space, Escape, Enter, R, F1, Count };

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
rate. The loop also ends when the game asks to quit (Escape on the menu) or `--frames N` runs
out. The stats line, the best distance file and the tuning reload are `src/app/` and
`engine::FileWatch`, left out of the sketch.

## Build system and cross-platform matrix

`cmake/backend.cmake` picks the backend from `CMAKE_SYSTEM_NAME` (override with
`-DRUN_PLATFORM=cocoa|win32|x11|stub`) and links only that OS's libraries.

| Platform                       | Toolchain                                     | Backend                                   | Link                                                             | Packaging                                   |
| ------------------------------ | --------------------------------------------- | ----------------------------------------- | ---------------------------------------------------------------- | ------------------------------------------- |
| macOS 13+ (arm64 + x86_64)     | Apple clang 15+, Ninja, Xcode CLT             | `platform_cocoa.mm`                       | `-framework Cocoa -framework OpenGL`, `-DGL_SILENCE_DEPRECATION` | `42run.app`, assets in `Contents/Resources` |
| Windows 10/11 x64              | MSVC 2022 (`/std:c++20 /W4 /WX /permissive-`) | `platform_win32.cpp`                      | `opengl32 gdi32 user32 shcore`                                   | `42run.exe` + `assets/` zip                 |
| Linux (Ubuntu 22.04+, NixOS)   | GCC 13 / clang 17, Ninja                      | `platform_x11.cpp` (Wayland via XWayland) | `X11 GL` (+ `Xext`)                                              | tarball, optional AppImage                  |
| Linux Wayland (optional, M5.6) | same                                          | `platform_wayland.cpp`                    | `wayland-client wayland-egl EGL xkbcommon`                       | same tarball, chosen by `WAYLAND_DISPLAY`   |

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

    > **2026-10-17 note:** asset kit v0.2 imported. The generator scripts live in `tools/`, the generated
    > files (46 OBJ, `palette.png`, `kit.json`, `chunks.json`, kit `README.md`) in `assets/`, and the
    > reference renders + concept board in `docs/kit/`. The kit has **46** meshes, not 49 (M3.1 adjusted).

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
> **2026-10-17 note:** M0.7 and M0.8 are done on the Mac right after M0.4; M0.5 (NixOS VM) and
> M0.6 (Windows) follow as separate sessions on those machines. M0.7's test reads `assets/kit.json`
> because `palette.bmp` only exists after M1.7.

> **2026-10-18 note (M0.5):** the Fedora VM's GPU path is virgl (Mesa, 4.0 core max), so the 4.1 request is
> refused there; `LIBGL_ALWAYS_SOFTWARE=1` (llvmpipe, 4.6 core) is the VM dev setting. Open decision for
> M1.3: stay at 4.1 / `#version 410` (plan) or drop to 4.0 / `#version 400`, which the subject allows and
> would run hardware-accelerated in the VM.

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
> **2026-10-18 note:** the Linux VM is Fedora (not NixOS); packages via dnf, see README at M0.10.
>
> **2026-10-18 note:** tests use Catch2 v3 (amalgamated pair vendored in `third_party/catch2/`, test-only)
> and Claude Code writes all of them; the user writes the code under test.
>
> **2026-10-17 note:** the fs helpers live in `src/platform/fs/` (`fs.hpp`, `fs_posix.cpp`, `fs_win.cpp`);
> `readFile` is portable standard C++ and lives in `engine/io.{hpp,cpp}` instead of the platform layer.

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
> **2026-10-20 note (M1.3):** GL version decision closed: stay at 4.1 / `#version 410 core`; all three
> targets already give 4.1 and dropping to 4.0 only buys hardware virgl in one VM. The class is
> `engine::ShaderProgram` (`src/engine/shader/`). Its done-when (bad shader prints the GLSL log with the
> file name, old program survives, no rebuild every frame) is proven by `tests/test_shader.cpp` against a
> fake GL table; the first real-driver run is M1.4, where the first `.vert`/`.frag` exist.

- [x] **M1.4 First triangle**: VAO + VBO, `#version 410 core`. Done when: renders on all three
      OSes (screenshots in `docs/`).
> **2026-10-20 note (M1.4):** done on all three OSes (`docs/progress/m1/*-triangle.png`; the macOS
> `-reloaded` one is after a live edit of `triangle.frag`). Added on the way: `--frames N`
> (exit after N frames) and a Linux CI smoke step that runs the game under Xvfb + llvmpipe, so every push
> compiles the real GLSL; Debug builds read `assets/` from the source tree (`RUN_DEV_ASSET_DIR`) so hot
> reload sees edits, Release and the tests keep the exe-relative copy.

- [x] **M1.5 Mesh + OBJ loader**: `Mesh` owns VAO/VBO/EBO, interleaved pos/normal/uv; parse
      `v/vt/vn`, `f a/b/c`, dedupe with a hash map, triangles only. Done when: `tests/test_obj.cpp`
      loads `desk.obj` → 32 vertices / 48 triangles; draws in solid color.
> **2026-10-22 note (M1.5):** split into `engine/mesh/obj.*` (CPU: `Vertex`, `MeshData`, `parseObj`/`loadObj`)
> and `engine/mesh/mesh.*` (GPU `Mesh`), so the parser is unit-tested without a context. desk.obj's
> "32 vertices" are the `v` lines; after v/vt/vn deduplication it is 96 GPU vertices / 144 indices.
> The kit's meshes moved to `assets/models/` (+ `palette.mtl`), kit.json and the Python tools follow.
> `tests/test_obj.cpp` also drives `Mesh` through the fake GL table.

- [x] **M1.6 Camera**: `{ pos, target, fovY }` → view/projection; debug orbit on mouse drag.
      Done when: desk orbits without distortion across window resizes.
> **2026-10-23 note (M1.6):** `engine/camera/`: `Camera {position, target, up, fovY, zNear, zFar}` with
> `view()/projection(aspect)/viewProjection(aspect)`, and `OrbitCamera {target, distance, yaw, pitch}` for the
> debug orbit (yaw 0 / pitch 0 = behind the target on +Z; pitch clamped to +-89 deg). Mouse input added to the
> platform layer on all three backends: `InputState::mouse` = position (window points, top-left origin),
> per-poll dx/dy/scroll, left/right button. Grab convention in main: the desk follows the mouse.
> `tests/test_camera.cpp` covers both structs.

- [x] **M1.7 BMP loader + Texture**: 54-byte header, bottom-up rows, BGR, `GL_RGB8`,
      `GL_NEAREST`, no mipmaps; run `tools/png2bmp.py` for `assets/palette.bmp`.
      Done when: desk shows wood and charcoal, not a blurred average.
> **2026-10-23 note (M1.7):** `engine/texture/bmp.*` (`Image` = tight RGB, bottom row first; `parseBmp` on a
> byte span, `loadBmp`) and `engine/texture/texture.*` (`Texture`: GL_RGB8, UNPACK_ALIGNMENT 1, GL_NEAREST,
> clamp, `bind(unit)`). Textures live in `assets/images/`; `tools/png2bmp.py` writes `palette.bmp` from the
> kit's `palette.png` (Pillow, 24-bit BI_RGB). `tests/test_bmp.cpp`: hand-built BMPs incl. padding and a
> non-54 offset, nine rejection cases, the palette's swatch colors, Texture through fake GL.

- [x] **M1.8 Lighting**: directional Lambert, then the 3-step toon ramp from `assets/README.md`;
      normal matrix = `transpose(inverse(mat3(model)))`. Done when: rotating `spirit_house` shows
      three distinct bands.
> **2026-10-24 note (M1.8):** `math::normalMatrix(model)` = transpose(inverse) of the linear part as a Mat4
> (GLSL takes `mat3()` of it), falling back to the linear part for a singular model. `engine/lighting/lighting.hpp`
> (header-only): `DirectionalLight`, `kDefaultLight` = normalize(0.4, 0.8, 0.45) so axis-aligned kit faces hit
> all three bands at once, ramp constants and `toonRamp()` as the CPU mirror of `mesh.frag`. Shaders take
> `uModelMatrix` / `uViewProjectionMatrix` / `uNormalMatrix` / `uLightDirection`; main spins `spirit_house`
> with `rotateY(steady_clock seconds)`. Build fix: the exe-relative `assets/` copy is now its own `run_assets`
> target (`copy_directory_if_different`, CMake >= 3.26) so asset-only edits refresh what the tests read.
> `tests/test_lighting.cpp`: normalMatrix under rotation / translation / non-uniform scale / singular, ramp
> plateaus, the light, spirit_house bands under seven rotations, shader-text contract.
> Screenshot: `docs/progress/m1/macos-spirit-house-toon.png`.
- [x] **M1.9 Renderer skeleton**: `beginFrame(w,h)` (viewport, clear, depth, culling),
      `submit(mesh, model)`, `endFrame()` sorted by mesh. Done when: 200 desks at 60 fps in Debug.
> **2026-10-24 note (M1.9):** `engine/renderer/renderer.*`: `Renderer::create(assetRoot)` owns the mesh
> shader program and the palette texture; `beginFrame(w, h, camera)` (viewport, clear color, depth +
> cull, shader hot-reload poll, aspect falls back to 1 on a 0-height framebuffer), `submitMesh(mesh, model)`
> (named `submitMesh`, not `submit`; stores `const Mesh*`, so meshes must outlive and not move before
> `endFrame`), `endFrame()` sorts by VAO id, uploads per-frame uniforms once and model + normal matrix per
> item, binds each VAO once per run and returns `FrameStats{submitted, drawCalls, vaoBinds}`.
> `setClearColor` / `setLight` for the two per-scene knobs. main draws a 20 x 10 desk grid and prints
> ms/frame + stats once a second: 8.3 ms/frame (the 120 Hz vsync cap on the dev Mac), 200 draws,
> 1 VAO bind. `tests/test_renderer.cpp` drives the renderer through a fake GL table (real asset shaders
> and palette, inline meshes): frame setup, sorting, uniform frequency, stats, empty/discarded frames.
> Screenshot: `docs/progress/m1/macos-200-desks.png`.

Concepts: column-major `m[col*4+row]`, homogeneous coords and the perspective divide,
inverse-transpose normals, VAO/VBO ownership and rule of five, `GL_NEAREST` and the palette trick.

## M2 — Ugly but complete 42run

Goal: every mandatory requirement works with colored cubes (single `cube.obj` + palette).
At the end of M2 the project is defensible.

- [x] **M2.1 Game skeleton**: `Game::update/render`, `GameState { Running, GameOver }`, `Timer`.
      Done when: loop runs, Escape quits.
> **2026-10-24 note (M2.1):** `game/game.*`: `Game::create(assetRoot)` (move-only, owns its meshes and
> `Camera`), `update(dt, Input)`, `render(Renderer&) const` (submit only; main calls begin/endFrame),
> `state()`, `runTime()` (advances only while Running, frozen on GameOver), `endRun()`, `restart()`.
> `game::Input` is a struct of edge-triggered *actions* (left, right, jump, restart) that main maps from
> `InputState` (R or Enter = restart), so the game never sees key codes and tests build input by hand;
> restart input is honoured in GameOver only. The "Timer" is `engine/frame_timer/` `FrameTimer`: takes
> `Platform::now()` readings, returns dt clamped to [0, 1/20 s], unclamped `elapsedSeconds()`. main is
> now the plan's loop (platform, gl::load, Renderer, Game, FrameTimer, stats once a second via the
> platform clock). Placeholder scene: the M1.9 desk grid spinning with `runTime`. Tests:
> `test_frame_timer.cpp`, `test_game.cpp` (fake GL; first test to link the game library). Concept art
> lives in `docs/42run_concept.png`.
- [x] **M2.2 Player on lanes**: `{ lane, x, y, vy, state }`; x eases to `lane * 2` with
      `x += (target - x) * (1 - exp(-k*dt))`; Space jumps if grounded; gravity. Camera at
      `(0, 2.5, z + 3)` looking at `(0, 1.1, z - 8)`. Done when: smooth lane changes, lands on y = 0
      without jitter, jump clears 1.0 m and lasts ≈ 0.6 s.
> **2026-10-24 note (M2.2):** `game/player.*`: `PlayerTuning {laneWidth, laneEase, jumpHeight, jumpDuration}`
> with gravity `8h/T^2` and take-off speed `4h/T` derived; `Player::update(dt, Input)` steps the lane
> (clamped to -1..1, mid-air allowed), jumps only when grounded, semi-implicit Euler, lands by clamping
> to y = 0 while falling (so a zero-length frame cannot eat a jump), exact exponential easing. `Player::kSize`
> = 0.5 x 1.7 x 0.4 is the M2.6 AABB; the visual is `box.obj` scaled to it. `game/input.hpp` holds `Input`.
> Game owns the plan camera (frozen on GameOver) and a static 3-lane strip of `floor_tile_a` from z = +6 to
> -18; z does not move yet (M2.3). Tests: `test_player.cpp` (clamping, frame-rate-independent easing,
> apex/airtime at 60 and 120 Hz, landing exactness, no double jump), `test_game.cpp` extended (plan camera,
> player box model matrix). Video: `docs/progress/m2/macos-player-move.mov`.
- [x] **M2.3 Endless track**: z decreases at `speed`; ring buffer of `Chunk`s recycled to the
      front. Done when: ten minutes with no gaps and no per-frame allocation (`operator new` counter).
> **2026-10-24 note (M2.3):** `game/track.*`: `Chunk {zStart}` covers `[zStart, zStart + 12)`; `Track` is a
> fixed `std::array` of 9 slots with a head index (1 behind the player, 8 ahead = 96 m, min 90 m visible),
> `update(playerZ)` recycles the head slot to `frontZ() - 12` while its low edge is more than 6 m behind
> the player (`while`, returns the count), `covers(z)` loops the slots. `Player::moveForward(distance)`
> (z -= distance; forward is -Z); `Game::kSpeed` = 8 m/s constant until M2.9. Camera `zFar` = 80 m
> (`Game::kFarPlane`), asserted <= the shortest visible track so the far end never pops. Floor: 6 x 6
> tiles per chunk, `floor_tile_a`/`_b` checkered by `(row + col)` parity. `ShaderProgram::set*` take
> `std::string_view` with a transparent-hash cache so a cache hit allocates nothing. Numbers: 400
> recycles / 10 min at 120 Hz, 0 heap allocations over 600 full frames, 325 draws, 3 VAO binds, 120 Hz
> cap. Tests: `test_track.cpp` (layout, recycle timing, big jumps, reset, ten simulated minutes),
> `test_game.cpp` (run + restart, far-plane invariant, global `operator new` counter), `test_player.cpp`
> (`moveForward`). Video: `docs/progress/m2/macos-track.mov`.
- [x] **M2.4 Chunk format + loader**: `json2chunk.py` → `assets/chunks/<name>.chunk`
      (`asset x y z rotY scale`, `#` comments, `tags:` / `exit_y:` headers); parser with
      `std::getline` + `std::from_chars`; three hand-written cube chunks.
      Done when: `tests/test_chunk.cpp` round-trips a fixture and rejects a bad line with `file:line`.
> **2026-10-25 note (M2.4):** the format is OBJ-style keyword lines instead of `key:` headers: `tag <word>`
> (one per line), `exitY <n>`, `ceilingY <n>`, `place <asset> <x> <y> <z> <rotY> <scale>`, full-line `#`
> comments; chunk-local z in [-12, 0] with 0 at the entry edge (world z = `Chunk::zEnd() + local z`).
> `tools/json2chunk.py` writes the eight prefabs from `chunks.json` plus `cube_empty` / `cube_slalom` /
> `cube_wall` (916 placements in 11 files) and re-validates them. `game/chunk.*`: `Placement`, `ChunkPrefab`
> (`hasTag`), `parseChunk` / `loadChunk` returning `ChunkParseResult {data, error}` with compiler-style
> `name:line: message` errors; one `parseLine` per statement. The line/token/number helpers moved from
> obj.cpp into `engine/parsing.hpp` (header-only) and no stream is involved: `nextLine` on a string_view is
> the getline. Same step: every diagnostic in the tree now follows the convention in CLAUDE.md
> (`<source>[:line]: message`, lower-case, OS reason in parentheses, no duplicate prints up the layers).
> `tests/test_chunk.cpp`: grammar, defaults, CRLF/tabs, twelve rejection cases with `name:line`, all
> eleven files cross-checked against `assets/models/`.
- [x] **M2.5 Generator**: seeded `std::mt19937` (log the seed), pick by tag, never two `feature`
      chunks in a row, first two chunks after restart obstacle-free.
      Done when: a fixed seed gives the same sequence twice.
> **2026-10-25 note (M2.5):** `game/generator.*`: `ChunkLibrary` owns the loaded prefabs (`loadDirectory`
> sorted by file name, `withTag`, `find`); `Generator(pool, seed, GeneratorRules)` filters the pool in place
> each call (start phase: `start` chunks only; after a `feature` chunk: no `feature`; empty filter falls back
> to the whole pool) and picks with `rng() % n` so a seed replays identically on every platform; no
> allocation after construction. `Track::Chunk::data` points at the prefab; `reset(Generator&)` /
> `update(z, Generator&)` fill the slots. `Game::create(assetRoot, seed)` builds the `cube`-tagged pool
> (the kit prefabs join in M3 once their meshes load), prints `game: seed N`, and `render` now walks the
> placements (`box`, `floor_tile_a/b` via `meshFor`; others skipped). Restart uses `seed + 1`, so a session
> is a pure function of its first seed. main: `--seed N` / `--frames N` / `--help` via a small `parseArgs`;
> default seed from `std::random_device`. Renderer reserves its draw list so varying submit counts don't
> allocate. Tests: `test_generator.cpp` (library, determinism incl. a pinned first pick for seed 5489,
> start / feature rules, fallbacks, zero allocations), `test_track.cpp` (data in the slots), `test_game.cpp`
> (cube pool, same seed same track after 300 m, restart = seed + 1 and replayable).
- [x] **M2.6 Collision**: AABBs from `kit.json` bounds (swap x/z for 90° rotY); player AABB
      0.5 × 1.7 × 0.4; test current + next chunk; collectibles use spheres.
      Done when: `tests/test_collision.cpp` covers miss, lane hit, jump-over clear, land-on-top;
      F1 wireframes match the cubes.
> **2026-10-25 note (M2.6):** `assets/kit.txt` (from `tools/json2kit.py`): one line per asset with file,
> triangle count, bounds and collider kind (none / box / sphere r); the same table feeds the M3.1 mesh
> registry. `game/kit.*` parses it; `ChunkLibrary::resolveAssets(kit)` turns placement names into
> `const KitAsset*` once. `game/collision.*`: `Aabb::overlaps` is strict (touching faces miss, so a
> landing on a box top is a graze), `intersects(Aabb, Sphere)` by closest point, `placementAabb` = bounds
> scaled about the pivot, the four xz corners rotated about Y and enclosed (exact at multiples of 90°),
> translated to `(x, y, chunk.zEnd() + z)`; `playerAabb` = `Player::kSize` shrunk by a 4 cm skin;
> `findHit` over `Track::chunkAt(z)` and the next chunk, first Box collider wins, no allocation. Hit ->
> `endRun()` (M2.7 adds the rest). The slot behind the player eats the generator's first pick, so Game
> uses `startChunks = 3` for two obstacle-free chunks ahead. F1 (`Input::toggleDebug`) draws every nearby
> collider and the player box as wireframes: `Renderer::submitWireframe`, drawn after the solids with
> `glPolygonMode(GL_LINE)`, culling and depth test off (x-ray, so the skinned player box shows inside its
> solid). Tests: `test_kit.cpp`, `test_collision.cpp` (overlap, sphere, rotation/scale, player box, the
> PLAN scenarios, next-chunk hit, zero allocations, `chunkAt`), `test_renderer.cpp` (wireframe pass
> order and state restore), `test_game.cpp` (passive run dies on the first cube for four seeds, jump the
> bar and dodge the wall with a found seed, F1 toggles the overlay). Screenshot:
> `docs/progress/m2/macos-collision.png`.
- [x] **M2.7 Game over + restart**: hit → GameOver, speed 0, camera stops; R/Enter restarts
      with a new seed. Done when: ten restarts leak nothing.
> **2026-10-26 note (M2.7):** mostly already in place since M2.1-M2.6 (hit -> `endRun()`, no movement or
> camera update in GameOver, `runTime` frozen, R/Enter -> `restart()` with `seed + 1`). Added: `endRun` is
> idempotent and prints `game: over after N m, seed S (R or Enter to restart)` once; `Game::distance()`
> (metres, for the M2.8 meter); the game-over tell is the clear color (`kGameOverClearColor` via
> `Renderer::setClearColor` each frame) because a fallen player box lies below the camera's view and a
> HUD only arrives in M2.8. Tests (`test_game.cpp`): GameOver ignores lane/jump input and keeps player,
> camera and run time frozen while F1 still toggles; the clear color differs per state and returns on
> restart; ten endRun/restart cycles allocate zero bytes (global `operator new` counter) and each leaves a
> full cube track, the player at the origin and the seed advanced by one.
- [x] **M2.8 Distance meter**: `distance += speed * dt`; digit meshes (`tools/digits.py`) in
      ortho, top-right, depth off. Done when: matches a stopwatch within 1 % over 60 s.
> **2026-10-27 note (M2.8):** `tools/digits.py` writes `assets/hud/digit_0..9.obj` + `digit_m.obj`
> (seven-segment quads, 0.6 x 1 cell, +Z normal, white-swatch UV; outside `models/` since they are not kit
> assets). Renderer: `endFrame` refactored into passes over one `drawList()` helper (solids, wireframe
> overlay, HUD); `submitHud` draws last with `orthographic(0, 100*aspect, 0, 100)` on a 100-unit canvas
> (`kHudHeight`, `hudWidth()`), depth test off, `FrameStats::hudElements`. `game/hud.*`: `Hud::load`,
> `digitsOf` (units first, clamps to 0 and to nine nines), `layout` (the `m` at the top-right anchor,
> digits one `kAdvance` to the left each) and `drawDistance`; `Game` draws `distance()` in both states.
> The world light shades the glyphs at the middle band (81 % white) until M3.6's emissive mask. Tests:
> `test_hud.cpp` (glyph meshes flat/white/CCW with the expected triangle counts, load, layout counts and
> positions), `test_renderer.cpp` (HUD pass order, ortho upload, depth off/on, per-frame list),
> `test_game.cpp` (2 / 3 glyphs by distance, kept on game over, reset on restart; zero allocations).
- [x] **M2.9 Difficulty curve**: `speed = min(base + distance * k, maxSpeed)`; density via tags.
      Done when: a first-time player survives ≈ 30–60 s.
> **2026-10-27 note (M2.9):** `game/difficulty.hpp` (header-only, constexpr): `Difficulty {baseSpeed 8,
> maxSpeed 16, rampDistance 600, easyShareStart 0.5, easyShareEnd 0}` with `progressAt` / `speedAt` /
> `easyShareAt` as functions of distance run (12 m/s at ~30 s, the cap at ~52 s from a standing start).
> Density via tags: `Generator::setEasyShare(e)` forces a `start`-tagged pick with probability e after
> the start phase, drawn as `rng() % 1000` and only when e > 0, so share 0 replays every old seed
> bit for bit; the share is reset to `easyShareAt(0)` at every run start so a session stays a pure
> function of its first seed. `Game`: `speed_ = speedAt(distance())` once per frame (`speed()`), the
> move is sub-stepped to `kMaxStep` = 0.3 m with the collision check per step (16 m/s at the 1/20 s
> clamp is 0.8 m, more than the low bar's depth). Tests: `test_difficulty.cpp`, `test_generator.cpp`
> (share 0 unchanged, share 1 / 0.5 statistics, schedules replay, no allocation), `test_game.cpp`
> (speed follows the curve, frozen on game over, reset on restart; sub-stepping catches the bar at the
> clamped dt; restart replay with the share reset). Playtest: a practised run ended at 619 m (~53 s), so a
> first-timer lands inside 30-60 s. Screenshot: `docs/progress/m2/macos-difficulty-619m.png`.
- [x] **M2.10 Gate review**: tick every subject line (see appendix) against a feature; tag
      `v0.2-mandatory`. **Hard gate before M3.**
> **2026-10-27 note (M2.10):** appendix ticked line by line with the feature behind each (see below). One
> line stays open by design: "inspired by the architectural elements of the campus" is M3's job, M2 plays
> on cubes as planned. Added a `Makefile` wrapper over the presets (`make`, `make debug`, `make test`,
> `make run`, `make clean/fclean/re`) for the "Makefile-like" constraint, refreshed README.md (status,
> controls, flags), verified the Release preset runs with the copied assets. Tagged `v0.2-mandatory`.
- [x] **M2.11 Housekeeping** (pre-M3 audit, tier 1): file I/O reports the OS reason, one parse
      diagnostic formatter, parenthesised vector init everywhere, direct includes, dead API out.
> **2026-10-27 note (M2.11):** codebase audit before M3 (readability, structure, redundancy); the
> findings and the three-tier plan live in the session plan, this is tier 1. `engine::readFile(path, ec)`
> and `readTextFile` are silent and report through `std::error_code`; `readFileError` spells the one
> message `"<path>: cannot read file (<reason>)"`; `engine::parseError` formats every `<name>:<line>: <msg>`
> and `parsing.hpp` gained a binary section (`readU16/U32/I32`, from bmp.cpp). `Mesh::draw` and
> `Track::kChunkLength` (duplicate of `ChunkPrefab::kLength`) removed. Missing direct includes added after a
> one-shot `misc-include-cleaner` run. Tests: `tests/support/fake_gl.hpp` and `alloc_counter.hpp` replace
> the per-file fake GL tables and allocation counters (about 370 lines), `run_add_test(... ASSETS)`
> replaces the `add_dependencies` repeats, CI lint runs `json2chunk.py --check` / `json2kit.py --check`.
> Tier 2 (RAII `release()`, Track loop dedupe, camera rig constants, `ChunkData` -> `ChunkPrefab`,
> `engine/primitives.hpp`) follows as M2.12; tier 3 (header split, `namespace platform`) deferred to the M4 gate.
- [x] **M2.12 Housekeeping** (pre-M3 audit, tier 2): one `release()` per RAII type, one Track loop,
      one GL info-log reader, named camera rig, `ChunkPrefab`, `engine/primitives.hpp`.
> **2026-10-27 note (M2.12):** tier 2 of the audit. `Mesh`/`Texture`/`ShaderProgram` free through a
> private `release()` (destructor, move-assign, shader reload). `Track::update`/`reset` overloads share
> private `advance`/`refill`. `shader.cpp` reads shader and program logs through one `infoLog`.
> `Hud::layout` takes the digits as a span and `digitsOf` is public; this exposed and fixed the all-nines
> clamp (`999'999'999.0F` is not a float, it rounded to ten digits). `FrameTimer` owns the `--frames`
> limit (`frameLimitReached`), main's own counter is gone. Camera rig numbers are `Game::kCamera*`
> constants; `Renderer::clearColor_` defaults to black (the game sets it every frame). `loadDirectory`
> is a plain loop (sorted by filename, as before). `ChunkData` -> `ChunkPrefab`, `Chunk::data` ->
> `Chunk::prefab`. `unitCube()` moved from game.cpp to `engine/primitives.*` with `test_primitives`.
> Follow-up: `Chunk` (the Track ring slot) -> `PlacedChunk`, so the name pairs with `ChunkPrefab` and
> no longer suggests it lives in chunk.hpp.
- [x] **M2.13 main.cpp split**: command-line parsing and the stats line leave main.cpp for a testable
      `app` library.
> **2026-10-27 note (M2.13):** `src/app/` is a static library the executable links (app -> engine, never
> platform or game): `app::parseArgs` returns `OptionsParseResult` (options or a `main: ...` error string,
> the caller prints it and `kUsage`); `app::FrameReporter::tick(now, stats)` returns the once-a-second
> stats line as an optional string, main prints it. `engine::parseNumber<T>` in parsing.hpp is the one
> `from_chars` body; `parseInt`/`parseFloat` wrap it. main.cpp is the loop plus wiring. Tests:
> `test_options`, `test_frame_reporter`, `test_parsing` (the text primitives on their own).
- [x] **M2.14 Comment convention**: one style for declaration comments, applied to every header.
> **2026-10-27 note (M2.14):** survey of all 58 files under src/ found four comment shapes and most of
> game/ and platform/ undocumented. Convention (CLAUDE.md): `/** */` above the declaration in the header,
> one line when it fits else block form, third person, every type gets a line, functions when the
> signature does not tell the whole story (units, null, lifetime, order, printing, allocation), fields
> and constants take a trailing `// unit`, everything else stays `//`. Applied by Claude, reviewed per
> header. No tool enforces it; clang-format only wraps at 100 columns.

Concepts: frame-rate-independent easing, ring buffer vs `std::deque`, seeded RNG vs `rand()`,
swept vs discrete AABB (discrete is fine; cap dt).

## M3 — Art integration

Goal: cubes become the 42 Bangkok kit; runner is the hoodie character with the cat; the eight
chunk prefabs are the track. No new engine features.

> **2026-10-28 note:** M3.3 (track frames, 90° turns) inserted after the prefab chunks because it is the
> same mechanism as the stairs' `exit_y` (a chunk changes the track frame at its exit) and everything
> later composes with that frame: rig, collectibles, obstacles, fog, shadow fitting, origin rebasing.
> Former M3.3-M3.8 are now M3.4-M3.9.
> **2026-10-30 note:** turns dropped again, not needed for the gameplay; the track stays straight
> along -z and the elevation profile from M3.2 is the only per-chunk frame change. The original
> numbering M3.3-M3.8 is restored.

- [x] **M3.1 Asset registry**: `assets.cpp` loads every OBJ from `assets/kit.txt`
      (`name file tris`) into `std::vector<Mesh>` + `unordered_map<string, MeshId>`.
      Done when: all 46 meshes load in < 200 ms (Release); log prints the triangle total.
> **2026-10-30 note (M3.1):** `game/mesh_registry.*`: `MeshRegistry::load(kit, assetRoot)` uploads every
> kit asset in kit order, so a `MeshId` is the asset's kit position; names resolve by linear scan (only at
> resolve time), no hash map. `Placement::meshId` is set next to `kitAsset` by
> `ChunkLibrary::resolveAssets(kit, meshes)`, so `Game::render` is an index lookup and `meshFor` plus
> the three hard-coded meshes are gone; the player still draws the kit's `box` (`playerMeshId_`) until
> M3.3. The triangle column in kit.txt is not checked at runtime (a stale table is a data bug, not a
> launch failure); `test_mesh_registry` cross-checks it against the OBJ files instead. Release:
> `game: loaded 46 meshes, 3628 triangles in 2.3 ms`.
- [x] **M3.2 Prefab chunks**: all eight prefabs (`filler`, `lab`, `corridor`, `elevation`,
      `atrium`, `bridge`, `thai`, `start`); `stairs` carries `exit_y`, track keeps `baseY`; add
      `stairs_down`. Done when: a 5-minute run shows all types and no stair clipping
      (ramp `y_floor = baseY + 0.5 * (z0 - z)`).
> **2026-10-30 note (M3.2):** the floor is a track-space profile. `.chunk` gains `ramp <z> <length>`
> (`ChunkPrefab::rampZ/rampLength`, `floorAt(localZ)`: 0 before the ramp, linear to `exitY` over it;
> `exitY` without a ramp stays a step at the far edge). `PlacedChunk::baseY` accumulates the previous
> slot's `exitY` in `refill`/`advance`; `Track::floorAt(z)`; `Player::setGround` (grounded follows,
> airborne lands, the landing check uses the floor instead of 0); `placementAabb(..., chunkBaseY)` and
> `render` add `baseY`; the camera rides the floor under the player, not the player's y. The pool is
> `withTag("kit")`: `tools/json2chunk.py` tags every chunks.json prefab `kit`, writes `ramp -4 2` into
> stairs, tags `straight` as a second `start` chunk and derives `stairs_down` by mirroring `stairs`
> (exit -1, `ramp -6 2`); the three cube chunks stay as test fixtures. Chunk-local z is `z - zEnd()`:
> `zStart` is the far (-z) edge, `zEnd()` the entry edge the player crosses first (the M2.14 comments
> had this backwards). Deferred: a lane-0 run cannot reach `stairs_down`'s ramp (barrier at local -3) and
> the outer lanes graze the railings of `sky_walk`/`stairs`/`stairs_down` by 1 cm; both are M3.6/M3.8
> data fixes, listed under M3.6. Railings fixed the same day: the 18 `railing` placements in sky_walk and
> stairs were laid across the track (`rot_y` 0/180, spanning x = ±2.2..±4.2 and grazing the outer lanes);
> the kit note says along the edges, so they are now `rot_y` ±90 at x = ±3.2, a continuous balustrade
> that clears the lanes by 0.95 m. `Renderer::kDefaultDrawListCapacity` (1024) is below the worst frame
> of nine kit slots (up to 9 x 134 + 1 draws). `entrance` lost its two shut `door` meshes, which
> blocked the camera for 0.4 s every pass; its doorway is now 6 m (glass panels at x = ±4/±6/±8,
> pillars at ±4.2). `--ghost` (`Game::setGhost`) turns collisions off for playtesting while the track
> is not yet solvable; a session setting that survives restarts, F1 still outlines the obstacles.
- [x] **M3.3 Character rig**: six parts from `kit.json` attach offsets;
      `root = T(x, 0.8 + jumpY, z) * Ry(180°)`, limbs `Rx(±A sin(ωt))`, head bob, jump pose.
      Done when: reads as running at 8 m/s, feet don't sink.
> **2026-11-01 note (M3.3):** the sockets travel through the kit, not the code: `tools/json2kit.py`
> emits `attach <asset> <point> <x> <y> <z>` lines after each asset (char_torso's five, cat_body's
> neck and tail for M3.4), `Kit::load` parses them (`Kit::attach(asset, point)`, `attachments()`;
> an attach line must follow its asset's line). `game/character.*`: `Skeleton::fromKit` (nullopt
> when a socket is missing, `Game::create` prints the kit path), `CharacterRig` with
> `update(dt, distanceDelta, state)` (phase is distance-driven, 2π per `kStrideLength` 1.6 m,
> frozen in the air; jump weight blends at 15/s) and `pose(feet)` returning six `Mat4` by `Part`
> (`root = T(feet + (0, 0.8 + bob, 0)) * Ry(180°)`, limbs `root * T(socket) * Rx(angle)`, legs ±35°,
> arms ∓30°, bob 0.03 m upward only, jump pose = limbs hanging straight, a tuck constant can replace
> the 0 later). `Game` holds the rig and a `Part`-indexed mesh table (`char_arm`/`char_leg` shared
> left and right); the renderer sorts by mesh, so the six parts cost four VAO binds. `kBoxMeshSize`
> and the `box` lookup are gone. Tests: `test_character` (sockets, standing pose, cycle, swing,
> bob, jump blend, reset, no allocation), `test_kit` and `test_game` extended.
- [x] **M3.4 Cat companion**: three parts, x = −0.65, tail `Rz(sin)`, 80 ms lane lag. Cosmetic.
> **2026-11-02 note (M3.4):** `game/companion.*`: `CatSkeleton::fromKit` (cat_body's neck and tail
> sockets, already in kit.txt since M3.3) and `CompanionRig` with `update(dt, distanceDelta, playerX)`
> and `pose(floorY, z)`. The lane follow is the same exponential approach as the player's lane ease,
> time constant `kLaneLag` 0.08 s, so it is frame-rate independent; `reset(playerX)` snaps. The bob
> is distance-driven (`kStrideLength` 0.8 m, `kBob` 0.02 m upward only), the head nods with it, the
> tail wags on a clock (`kTailRate` 8 rad/s, `kTailSwing` 35° about z) and keeps wagging on the
> game-over screen. The cat stands at `player.x - 0.65`, `player.z + 0.3`, on `Track::floorAt` of
> its own z (15 cm below the player half way up the stairs), never jumps, has no collider.
> `Game::render` submits both rigs through one `submitParts` helper. Tests: `test_companion`;
> test_game checks the three cat draws, the lag and the snap, and the stairs floor.
- [x] **M3.5 Collectibles + score**: coin / thai_tea / thai_flower / royal_emblem (1/2/3/10),
      spin + bob, 0.15 s pop, recycle; HUD shows distance + score.
      Done when: never double-counts across a chunk recycle.
> **2026-11-03 note (M3.5):** pickups are no longer chunk placements (the 45 authored rows left
> chunks.json; 970 placements remain). `game/collectibles.*`: `LaneOccupancy::of(slot)` samples the
> slot's box colliders against a player-wide band per lane and metre (height-filtered against the
> floor there, so the stairs barrier on the upper floor counts and ceiling tiles do not);
> `CollectibleField` owns a 128-entry pool. `fill(slots)` lays rows into every slot beyond a zStart
> frontier: three 4 m segments per chunk, 60 % chance each, one lane drawn from the lanes clear over
> the row, one weighted kind (40/6/3/1), three items 1 m apart at floor + 1 m with a 0.7 rad phase
> step; one `std::mt19937` of its own seeded from the run seed, so chunk picks and replays are
> untouched and the draw count never depends on the chunk. `collect(playerBox)` runs in the
> sub-step loop (rest-position sphere, r 0.3 m), `tick` retires items kRecycleMargin behind the
> player and ages up to eight pops (0.15 s, scale 1 -> 1.6, oldest overwritten), `transformOf` spins
> at 3 rad/s and hovers 5 cm at 4 rad/s off a 2π-wrapped clock. The HUD gained a digits-only score
> row (`Hud::layout(row, withUnit)`, `drawScore`); `digitsOf` takes an int and clamps to an int
> nine-nines constant (the float version rounded to 10^9 and would have printed nine zeros). Tests:
> `test_collectibles` (occupancy on the real chunks, rows, determinism, weights, collect, tick, pop
> overflow, a 24 km walk without allocation), test_hud and test_game extended.
- [x] **M3.6 Obstacle semantics**: `jump` (crate, box, barrier, low_bar, fallen_monitor,
      turnstile) vs `dodge` (chair_stack, box_stack); always a solvable lane; low_bar spans two lanes.
      Also: `start` doubles as the generator's easy pool, so `entrance` (an outdoor plaza) recurs
      mid-run; give `straight` an `easy` tag, point `GeneratorRules`' easy picks at it and keep
      `start` for the opening three chunks only. Decide the barrier in front of stairs_down's ramp
      (local z = -3, lane 0; the outer lanes pass it since the railing fix below).
      The 1 m `jump` obstacles (barrier, crate, turnstile) equal the 1 m jump apex, so they clear
      only at the apex instant: raise `jumpHeight` or lower the assets. As of M3.2 every chunk has
      a route (stairs and stairs_down through the outer lanes).
> **2026-11-05 note (M3.6):** done by a different route than the lines above. Obstacles left the
> chunks: a chunk is scenery only and must leave every lane clear, enforced three times
> (`ChunkLibrary::resolveAssets` for `kit` chunks, `test_chunk`, `json2chunk.py --check`); the 21
> obstacle placements were removed from `chunks.json`. `game/lanes.hpp`: `LaneOccupancy`, a slot as
> 3 lanes x 12 one-metre cells of `CellKind` (`Free < Jump < Dodge`); grid coordinates are the
> source of truth for placed things and world coordinates are derived (`zOfCell`). `of()` survives
> as the validator only. `game/obstacles.hpp`: `ObstacleField`, a pool of 64 `Obstacle`s laid by
> `fill()` in patterns (`kPatterns`: single jump, single dodge, low bar, dodge pair, jump then
> dodge) relative to an anchor lane that stays open, mirrored when a piece would leave the track;
> nothing in the first 30 m, patterns at least `max(6, ceil(speed * 1 s))` cells apart across slot
> boundaries, nothing on a ramp or the cell either side, slots filled nearest first so ring order
> does not matter. The kinds are data: `kit.json` `lanes`/`context` -> `obstacle <asset> <1|2>
> <any|indoor|outdoor>` lines in `kit.txt` -> `KitObstacle` -> `ObstacleSpec`, classed Jump when the
> box top is at most `PlayerTuning::maxJumpTop()`; adding an obstacle is a kit edit, no code.
> `jumpHeight` 1 -> 1.25 m with `jumpClearance` 0.2, so the 1 m pieces clear with 0.25 m to spare and
> the stacks (1.4 m, 1.65 m) are the dodge kinds. `Difficulty`: `easyShare*` replaced by
> `obstacleDensityStart/End` 0.12 -> 0.30 (`densityAt`), the chance that a candidate cell starts a
> pattern; `minProgress` unlocks the harder patterns. `Generator`: the `start` tag rule and the easy
> share are gone; `GeneratorRules::flatStart` (3) makes the first picks flat chunks (`exitY == 0`) so
> a run begins on floor 0, and the feature rule stays. `CollectibleField::fill(slots, obstacles)`
> reads `ObstacleField::occupancyOf` and lays its rows on cells (anchors 0/4/8). `Game`: obstacles
> filled before pickups, `hit()` beside `findHit` in the sub-step loop, drawn from the pool, F1
> outlines each live obstacle's cached box. Known data gap: every dodge kind is `indoor`, so outdoor
> chunks get jump pieces only until the kit gains an outdoor dodge asset. Not done from the lines
> above: the `easy` tag (moot), the stairs_down barrier (removed with the other placements).
> Tests: `test_lanes.cpp`, `test_obstacles.cpp` (new), `test_game.cpp` (passive run dies on the first
> lane-0 obstacle, timed jump, sidestep, ghost mode, clamped-dt sub-stepping), `test_collectibles`,
> `test_generator`, `test_difficulty`, `test_kit`, `test_chunk`, `test_player` updated.
> **2026-11-06 note (lane constants):** first item of the post-M3.6 cleanup review. The lane
> geometry was written as literals in four files while `PlayerTuning::laneWidth` was a tunable
> nothing else honoured. `game/lanes.hpp` is now a header with no includes holding `kMinLane`,
> `kMaxLane`, `kLaneCount`, `kLaneWidth`, `laneX()`, `isLane()` and `laneIndex()`; the grid moved
> to `game/lane_occupancy.hpp/.cpp`; `Player::kMinLane/kMaxLane` and `PlayerTuning::laneWidth` are
> gone. Player, obstacles, collectibles and the grid all read the same constants.
> **2026-11-06 note (collision files dissolved):** second item of the cleanup review. Since M3.6
> the chunks are scenery, so `findHit` over the two nearby chunks never fired; it is removed with
> `Hit`. What `game/collision.*` held is now with its owner: `Aabb` (with `overlaps` and
> `overlapsSphere`, which replaces the `Sphere` struct and the free `intersects`) in
> `game/aabb.hpp/.cpp` with no game includes, the player box as `Player::box()` with
> `Player::kSkin`, and the placement box inside the validator in `lane_occupancy.cpp`. The hit
> tests are `ObstacleField::hit` and `CollectibleField::collect`. With the chunk hit test gone the
> validator is the only reader of a scenery collider, so it was widened to the whole track: the
> three lane bands are a full lane wide (x from -3 to 3, no gap between lanes) and any height
> above the floor counts. A `box` collider on a chunk asset now means "solid, keep it off the
> track"; anything over the lanes (M3.7 ceiling, lanterns) must be `none` in the kit. The nearest
> collider in the nine kit chunks is a sign at x = 3.03. Tests follow: `test_aabb.cpp`
> replaces `test_collision.cpp`, the box case moved to `test_player`, `chunkAt` to `test_track`,
> and the placement box (pivot scale, quarter turns, enclosing box at 45 degrees) is covered
> through `LaneOccupancy::of` in `test_lanes`.
> **2026-11-06 note (anonymous namespaces):** file-local helpers now sit in an anonymous namespace
> nested inside the file's own namespace (`namespace game { namespace { ... } }`), in every
> `.cpp` under `app/`, `engine/` and `game/`, so they no longer qualify their own layer's names.
> `main.cpp` and the platform backends keep theirs at file scope: their types are global.
> **2026-11-07 note (more cleanup items):** `ChunkLibrary` moved from `generator.hpp` to
> `chunk.hpp/.cpp`, next to the prefabs it owns; `generator.*` is the Generator and its rules
> only. `kPi` and `kTau` live in `engine/math/constants.hpp` (three private `kTau` copies gone).
> `Skeleton` is `CharacterSkeleton`, matching `CatSkeleton`.
> `LaneOccupancy::of` takes a `ChunkPrefab` and works in chunk-local space, so the validator no
> longer builds a fake slot and `chunk.cpp` and `lane_occupancy.hpp` no longer include `track.hpp`.
> **2026-11-07 note (one asset handle, data out of the parsers):** a `KitAsset` now carries its
> `index`, an `AssetId` (its position in the kit, which is also its mesh in the `MeshRegistry`).
> `Placement::meshId`, `ObstacleSpec::mesh`, `MeshRegistry::find` and the registry's name list are
> gone, and with them two "unknown mesh" errors that could never fire. `resolveAssets` and
> `ObstacleField::create` take the kit only, so `chunk.hpp` and `obstacles.hpp` no longer reach GL
> and `test_obstacles` and `test_collectibles` run without the fake GL table. In the engine,
> `Vertex` and `MeshData` live in `mesh_data.hpp/.cpp` and `Image` in `image.hpp/.cpp`; `obj.hpp`
> and `bmp.hpp` are included only by the three files that read a file (`mesh_registry.cpp`,
> `hud.cpp`, `renderer.cpp`).
> **2026-11-07 note (each subsystem resolves its own assets):** `CharacterRig`, `CompanionRig` and
> `CollectibleField` have a `create(kit)` like `ObstacleField`, each with its own table of asset
> names and its own mesh ids; the shared lookup is `Kit::resolve`. `Game::create` lost its three
> loops and `Game` its two id arrays: one line per subsystem, eleven constructor arguments instead
> of thirteen. The constructors are private, so the tests build rigs from a five-line kit text.
> **2026-11-07 note (tuning, braces):** `GameTuning { PlayerTuning player; Difficulty difficulty;
> GeneratorRules generator; }` is the third argument of `Game::create`; each part goes to its
> owner and the bundle is not kept. The defaults are the shipped game, so `main.cpp` is unchanged,
> and `test_game` can now ask for a run with no obstacles, with an obstacle at every candidate, at
> a fixed speed, with another jump or with a long flat start. Constructor member initializers use
> braces everywhere, except a `vector` built from an iterator pair (`Generator::pool_`), where
> braces would read as a list of two elements.
> **2026-11-07 note (one parser convention):** every parser prints its compiler-style line
> through `engine::parseError` or `engine::readFileError` and returns empty on failure: `optional`
> for OBJ, BMP and chunks, `bool` for `Kit::load` and `ChunkLibrary::loadDirectory`.
> `ChunkParseResult` is gone; the line parsers all return a `std::string` reason, empty on
> success. `test_chunk` captures stderr and checks for exactly one line, no trailing period.
> **2026-11-07 note (platform namespace):** `Platform`, `Key`, `InputState`, `Dimension`,
> `WindowDesc`, `MouseState` and `createPlatform` live in `namespace platform`, next to
> `platform::fs`. The backends nest their anonymous namespace inside it like every other file; in
> the Cocoa backend the `@interface`/`@implementation` blocks stay at global scope and name the
> class as `platform::PlatformCocoa`.
> **2026-11-07 note (wrapTau):** `math::wrapTau(angle)` folds an angle into [0, kTau), guarding
> the float case where a hair below zero rounds up to a full turn; it replaces the fmod-and-fix
> idiom in both rigs and the collectible clock. `test_math` covers it.
> **2026-11-07 note (HUD meshes):** `Hud` keeps its digit glyphs in a `std::vector<engine::Mesh>`
> filled in the loading loop, so the `std::apply` that built an `std::array<Mesh, 10>` from a
> `MeshData` array is gone; `kDigitCount` names the ten.
> Glyph counts are `std::size_t` end to end (`kMaxDigits`, `digitsOf`, `layout`, the loops), so
> the file went from twelve `int`/`size_t` casts to one, where a digit value indexes the mesh
> table; the remaining casts are float conversions.
> **2026-11-07 note (Track test-only API):** `Track::reset()`, `update(float)`, `frontZ`, `backZ`
> and `covers` had no caller in the game and are gone. `test_track` drives the ring with a
> Generator over one flat prefab and reads the edges off `chunks()`; `test_game` asks `chunkAt`.
> **2026-11-07 note (cube fixtures out of assets/):** the three `cube_*.chunk` files the game
> loaded and never picked live in `tests/fixtures/chunks/`. `tools/json2chunk.py` writes and
> checks both directories; `run_add_test` hands every test the absolute path as
> `RUN_FIXTURE_DIR`, read through `tests/support/fixtures.hpp`. `assets/chunks/` holds the nine
> kit chunks only (832 placements then; 829 since M3.7d took three lanterns out of the view on
> 2026-11-09). A build directory from before keeps stale copies of the
> three files next to its binaries until `run_assets` is re-run after deleting them.
> **2026-11-07 note (asset generators):** `kitgen.py` reproduces the checked-in `kit.json`
> byte for byte again: an obstacle's `lanes` and `context` are arguments of its `register(...)`
> call, so running it no longer strips the spawn data. `chunks.py` is retired: the layouts in
> `assets/chunks.json` were tuned by hand after it last ran (railings, pillars, the stairs ramp,
> no authored obstacles or pickups), so the JSON is the source and `json2chunk.py` its converter.
> The README commands say so.
> **2026-11-07 note (backend.cmake, test helpers):** `cmake/backend.cmake` lists the four
> backends that exist and nothing else: the "not written yet, use the stub" fallback, the
> `EXISTS` guards and the Wayland branch are gone (the `linux-wayland` preset with them; M5.6
> brings both back with the file). `CaptureStderr` and `TempDir`, pasted into ten and five test
> files, live in `tests/support/capture_stderr.hpp` and `tests/support/temp_dir.hpp`.
- [x] **M3.7 Scene dressing**: ceiling, lights, lanterns; `white` and `screen_glow` swatches
      emissive via `uEmissiveMask`. Done when: monitors glow in the dark corridor, one shader.
> **2026-11-07 note (M3.7):** the ceilings, strip lights, ring lights and lanterns were already in
> the M3.2 chunks, so this step is the emissive path only. The mask is a second texture in the
> palette's layout, `assets/images/emissive_light_mask.bmp` (from `emissive_light_mask.png`, written
> by `kitgen.py` from its `EMISSIVE` set, white at `white` and `screen_glow`, black elsewhere), bound
> on unit 1 as `uEmissiveLightMask`; `mesh.frag` samples it at the same uv and mixes the lit color
> toward the base color, so one shader serves everything and the HUD glyphs (white swatch) are no
> longer shaded (closes the M2.8 note). The alternative, a bitmask uniform of swatch indices, would
> have put the 8x6 grid in the shader and swatch positions in C++. `mesh.frag` refactored:
> `toonRamp` and `lighting` functions, named constants matching `lighting.hpp` plus `kAmbient`
> (0.38; the old 0.62 was `1 - kAmbient`). Tests: `test_lighting` (constants by declaration, the
> mask uniform and the mix), `test_renderer` (two textures, mask-only failure releases the program
> and the palette, both samplers and units set per frame), `test_bmp` (the mask on disk). Found on
> the way: numpy versions disagree on `-0.0000` in `vn` lines; kitgen now adds `0.0` before
> formatting, a one-time sign-only rewrite of 44 OBJ files.
- [x] **M3.7b Room brightness**: the generator picks a light level per slot (1, 0.55 or 0.25;
      outdoor chunks and the flat-start picks stay 1), the vertex shader blends between slots over
      4 m. Done when: one chunk shows up lit and dark on the same seed, no step at a chunk edge,
      the HUD unaffected.
> **2026-11-07 note (M3.7b):** nothing in the chunk data: `Generator::nextChunk` returns a
> `ChunkPick` (prefab + `lightLevel`), drawn from the same seeded stream on every pick so a seed
> still replays the run; `PlacedChunk::lightLevel` travels with the prefab. The gradient is
> per vertex, not per draw (a per-object value would step every 2 m floor tile): `Game::render`
> hands `Renderer::setBrightnessZones` one `(zStart, zEnd, value)` per slot, `endFrame` uploads
> them as `uBrightnessZones[16]` + `uBrightnessZoneCount` and sets the count to 0 for the
> wireframe and HUD passes; `mesh.vert` sums soft-box weights per zone (`1 - smoothstep` over
> `kBrightnessBlend` 4 m at each edge, adjacent zones share an edge so the weights sum to 1) and
> adds the uncovered remainder as full brightness, `mesh.frag` scales the lit color before the
> emissive mix. New `ShaderProgram::setVec3Array`. Tests: `test_generator` (levels, outdoor and
> flat-start rules, replay, one draw per pick), `test_track` (level copied on reset and recycle),
> `test_shader` (the array setter), `test_renderer` (packing, count order around the passes,
> persistence, the sixteen cap), `test_lighting` (shader declarations mirror the constants),
> `test_game` (zones match the ring every frame, restart, zero allocations). Point lights from
> the lamps are deferred to M4 (after fog): sixty lights in view need a UBO and per-draw light
> sets, a real engine step.
- [x] **M3.7c Point lights**: lamps and screens are light sources; a `light` line per kit asset
      (offset, color, reach), gathered per frame from the ring, nearest sixty-four uploaded as
      uniform arrays, summed per fragment with a hard reach. Done when: pools of light on the
      floor under the strip lights, a warm glow under each lantern, a teal wash on each desk;
      lit rooms do not blow out; zero allocations.
> **2026-11-08 note (M3.7c, replaces the M4 deferral in the M3.7b note):** uniform arrays, not a
> UBO: 64 lights as `vec4` position + radius and `vec3` color are 448 components, under the 1024
> GL 4.1 guarantees a fragment shader, and it is the brightness-zone pattern again (two array
> uploads and a count per frame, zero per draw, count 0 for the wireframe and HUD passes). The
> kit carries the lights (`KitAsset::light`, a `light` line that follows its asset line like
> `attach`; `kitgen.py` `register(light=...)`, `json2kit.py` emits and checks it); `Game::render`
> transforms each lit placement's offset through the placement's own model matrix and, past the
> cap, keeps the nearest by `|z - player z|` with `std::nth_element`. The point term is not toon
> ramped: soft pools under a cel-shaded sun; room brightness scales the sun only, so lamps are
> what stays bright in a dark room. Attenuation `(1 - d / r)^2` reaches 0 at the reach, so nothing
> pops at the edge. New `ShaderProgram::setVec4Array`, `Uniform4fv` in the loader. The lamp
> colors in `kitgen.py` carry a 1.4 factor over the first draft, because the squared falloff is
> 0.52 under a strip light where the linear one was 0.72.
- [x] **M3.7d Tuning file**: every number that shapes a run (`player.*`, `difficulty.*`,
      `generator.*`, `spawn.*`) in `assets/tuning.txt`, loaded with `--tuning FILE` and reloaded
      when the file changes; the lanterns no longer block the view. Done when: a saved edit
      shows in the running game within a frame, a bad save keeps the old values and prints one
      line, the shipped file equals the defaults, zero allocations on reload.
> **2026-11-09 note (M3.7d):** a text file over ImGui: no new third-party code, works on all
> three CI targets without a window, and the tuning sessions are diffs of one file. Grammar
> `<section>.<key> <value>`, comments on their own lines; `parseTuning` reuses `engine::nextLine`
> and prints `<file>:<line>: <message>` like the chunk and kit parsers. `engine::FileWatch` polls
> `last_write_time` once per frame (the constructor stats the file, so the first `changed()` is
> false). `Game::applyTuning` forwards to `Player::setTuning`, `Generator::setTuning`,
> `ObstacleField::setTuning` and `setMaxJumpTop`: player, curve and spawn rhythm apply from the
> next frame, the generator rules and the opening from the next restart, so a run in progress is
> never rebuilt under the player. The spawn rhythm (`openingMeters`, `minGapSeconds`,
> `minGapCells`) moved from `ObstacleField` constants to `SpawnTuning`. One naming rule, the file's
> section plus `Tuning`: `Difficulty` became `DifficultyTuning`, `GeneratorRules` became
> `GeneratorTuning`, and every holder has a `setTuning`. `ShaderProgram` polls its two files through
> `FileWatch` as well. `tools/trackdump` (2026-11-09) replays the spawner without the game and prints
> the lane grid per metre with stats, so a tuning is read off a text file before it is felt; the
> first dump showed why density alone does nothing: the gap `max(6, ceil(speed * 1))` caps the
> field at one pattern per 9 to 17 m, and 80 of 100 pattern weight is a single piece in one lane.
> The pattern table's weights and unlocks are live too: `PatternSpec::name` is the key,
> `SpawnTuning::patterns` (a `PatternTuning` per entry, defaulted from the table) is what
> `rollPattern` draws with, `patterns.<name>.weight 0` disables an entry and an all-zero table
> spawns nothing; the roll still takes one RNG draw, so a seed replays the same field.
> Lanterns: hang shortened
> to 0.72 m in `kit_concept.py` and the centre-column lanterns dropped from `thai_area`, because
> the line of sight from eye y 2.5 to y 1.1 eight metres ahead clipped the old 1.1 m tassels.
- [x] **M3.7e Patterns as rows**: a pattern is rows of `.JD` cells, one per metre, written in
      `assets/tuning.txt` as `pattern <name> <weight> <unlock> <row>...`; the file is an asset the
      game always loads and hot-reloads; one-lane pieces only. Done when: `trackdump` shows `DJD`
      walls and multi-row corridors from the file alone, a pattern edit shows in the running
      game on save, no C++ names a pattern or a lane count, zero allocations on reload.
> **2026-11-09 note (M3.7e):** the anchor-lane stamps could never force a player who already sat
> in the open lane to react, and every new pattern was a rebuild. Now `game/pattern.hpp` holds
> `Pattern` (fixed `kMaxPatternRows` = 8 rows of three `CellKind`, weight, unlock) and
> `PatternSet` (`kMaxPatterns` = 16), both trivially copyable inside `SpawnTuning`, so `fill`
> and `applyTuning` still allocate nothing; names live only in the parser's duplicate check.
> `ObstacleField::fits` wants every J or D cell on a Free plan cell with the last row inside the
> slot, `stamp` places the cells row by row with a spec per cell for the slot's context, and the
> parser enforces "one lane Free or Jump through every row", which with the gap rule keeps a run
> solvable by construction. A Jump in the path lane is the only forcing cell: `DJD` is the
> hurdle wall. The two-lane low bar and the `lanes` column of kit.txt, kit.json, `kitgen.py`
> `register()` and `json2kit.py` are gone; `low_bar` stays scenery. `Game::create(assetRoot,
> seed)` loads `assetRoot/tuning.txt` like `kit.txt`, the three-argument overload takes a loaded
> tuning, `main.cpp` watches whichever file it loaded, so a save of the asset file reloads in a
> Debug build without any flag. The shipped scalars are back at the struct defaults; the
> 2026-11-09 experiment (density 0.35 to 0.8, gap 0.4 s and 1 cell, ramp 300 m) is a one-save
> change away and `trackdump` reads it off before it is felt.
- [x] **M3.7f The pattern owns its gap and its difficulty**: `pattern <name> <weight>
      <difficulty> <gap> <rows>`; the gap after a stamp is the stamp's own, in seconds times the
      speed; patterns are drawn through a triangular window around the ramp progress
      (`spawn.difficultyWindow`); no global gap. Done when: trackdump shows the hard patterns
      taking over past the ramp's middle and the singles fading, "free metres between events" min
      equals the smallest gap at that speed, zero allocations on reload.
> **2026-11-09 note (M3.7f):** the global gap fought the patterns (one rhythm for a single jump
> and a corridor) and unlocks were cliffs. Seconds for the gap because the reaction distance
> doubles over the ramp; `ObstacleField::gapCellsAfter(pattern, speed)` = ceil(speed * gap).
> `rollPattern` scales each weight by max(0, 1 - |difficulty - progress| / window) and falls back
> to the base weights when nothing is inside the window, so a coverage hole in the set never
> empties the field; one `rng_()` draw as before, mapped to [0, sum) as a float. A `gap 0` is
> legal and the author's risk. Removed: `spawn.minGapSeconds`,
> `spawn.minGapCells`, `ObstacleField::gapCells`, `Pattern::unlock`.
> **2026-11-09 note (trackdump removed):** the spawner replay tool under `tools/trackdump`
> (added with M3.7d, mentioned in the notes above) did its job for the pattern redesign and was
> removed the same day to keep the repo to the game, its tests and the Python asset pipeline.
- [ ] **M3.8 Art pass**: orbit-walk the chunks; fix lane collisions, z-fighting, pop-in
      (far plane 80 m, clear color = fog color).
      To look at, as of 2026-11-12, none of it yet seen in a run:
      the three campus chunks and the reworked `sky_walk`; the window walls, which show only
      sky; a menu, pause and game-over screen at night, where the screen's post tint comes on
      top of night 0.25; a corridor's far end at dusk, fogged toward orange; the lampless plaza at
      night; glass in a row in `open_space`, the railing, a turnstile up close; hop, hurdle and
      dodge at 16 m/s; the meter's digits at their real size; the outline in a run, and the
      lines inside the runner's figure as the limbs move.
      Done when: every chunk has been walked in the inspect mode by day and by night, and what
      was found is fixed in the data or filed as a step.
> **2026-11-10 note (M3.8, the tool):** the walk is an inspect mode inside the game, not a
> separate viewer: F1 pauses the run (no movement, spawning, collision or run time) and orbits the
> slot under the player with `engine::OrbitCamera` through `game::Inspector`, which also owns the
> collider overlay and its unit cube (so it needs a GL context, like the rest of the scene).
> Enter steps the ring, Space toggles the wireframes, the arrows and a left-button drag orbit, the
> wheel zooms by `kZoomPerNotch` per notch; F1 again resumes on that frame. The fog is lifted
> while inspecting so far slots show. `game::Input` split into `PlayInput`, `InspectInput` and
> the F1 toggle; main.cpp's `mapInput` fills both halves every frame and the game reads the one
> its mode wants, so Space and Enter serve both. The collider overlay no longer exists during a
> live run; it comes back as a flag if ever needed. The walk itself and the asset fixes are the
> rest of the step.
> **2026-11-02 note (camera framing, fixed with M3.4):** at 3 m back the 50° frame's bottom edge
> met the ground 0.6 m up at the player (feet cut off) and 0.8 m up at the cat (hidden), and lane
> -2 sat ~38° off-axis with half the torso outside a 16:9 window. `kCameraBack` 3 -> 4.5 m: the
> bottom edge now reaches the floor 0.25 m behind the feet and just under the cat, lane ±2 is 27°
> off-axis, and the camera still sees a 1 m barrier 10 m ahead over the player's head (5° to
> spare; 5 m would leave 3.5°). No sway: the camera stays on x = 0.
- [x] **M3.9 Obstacle taxonomy**: every obstacle reads at a glance as one of four classes with a
      fixed top: **hop** 0.5 m (at most 1.0 m deep), **hurdle** 1.0 m (at most 0.6 m deep),
      **dodge** at least 1.8 m, **slide** underside 1.1 m (M4.8). No obstacle top in the dead band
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
> **2026-11-12 note (M3.9-M3.11, assets only):** done in the tooling; no game code changed.
> Heights snapped: `box` 0.6 -> 0.5 m (hop), `crate` 1.0 m deep -> 0.6 m, `turnstile` 1.02 -> 1.0 m
> and 1.0 -> 0.6 m deep (now `any`), `box_stack` 1.405 -> 1.8 m, `chair_stack` 1.65 -> 1.8 m;
> `fallen_monitor` (0.3 m) is scenery. New in `tools/kit_campus.py`: obstacles `cone_bar`, `poufs`,
> `barricade`, `kiosk` (lit screen), `banner_stand`, `menu_board`, and 28 scenery pieces
> (skybridge truss, roof, deck and parapet, rail track, grass, three stall fronts, garden rail,
> white column, post box, asphalt, carport, two cars, scooter, brick block, gloss floor,
> shutter, EXIT sign, stripe and cluster floors, accent wall, lounge bench, plant shelf, and
> `speed_gate`, the turnstile mesh as scenery because a chunk may not place an obstacle). The
> kit is 80 assets and 7308 triangles, 12 obstacles: hops `box`/`cone_bar`/`poufs`, hurdles
> `barrier`/`barricade`/`crate`/`turnstile`, dodges `banner_stand`/`box_stack`/`chair_stack`/`kiosk`/
> `menu_board`. `food_arcade` is not tagged outdoor: it has a roof, and outdoor means open sky
> (daylight 1.0), so it draws indoor obstacles. The vivid pass is data: ceilings are light
> (`ceiling_tile` underside cream), desks white, plain walls are `wall_accent`, teal floor
> stripes every 6 m, the cluster floor in desk_area. 12 chunks, 1182 placements.
> Still yours: a class on `ObstacleSpec` and `j`/`J`/`D` pattern rows (hop and hurdle are both
> `J` until then).
> **2026-11-12 note (official 42 logo):** `docs/kit/42_logo.svg` is traced into eight convex
> pieces (`LOGO_42`, `logo_42()` in `tools/kit_concept.py`) and extruded onto `pillar_42`, the
> hoodie, the `sign` and the `banner_stand`, replacing the box-built 42. `tools/digits.py` redraws
> the HUD digits and capitals in the logo's style: a 3 x 5 grid of 0.2 cells, each full, empty or
> a 45-degree half (the font's 4 is the logo's shape), so strokes are 0.2 thick instead of
> 0.14. Same 0.6 x 1 cell and origin, so the HUD layout is unchanged. Kit: 7340 triangles.
> **2026-11-12 note (review of the campus update):** four follow-ups, tooling and tests only.
> - The HUD font had near-twins on its 3 x 5 grid: an 8 differed from a 0 by one cell, and
>   1782 read as 1702 on the menu. `tools/digits.py` gains two cells, `>` and `<`, a full
>   cell with a notch cut into one side. The 8 is pinched at the waist, the B notched on the
>   right, and the Q has a tail in its counter. Every pair of digits is now about 1.5 cells
>   apart, which `test_hud` holds. A 0 and an O are still the same glyph; no line of text shows both.
> - The `collider` strings in `kit.json` were typed by hand and seven had drifted from their
>   mesh, `menu_board` by 28 cm. `register()` in `kitgen.py` now writes the box size from the
>   measured bounds. The game always read the bounds, so nothing changes in play.
> - The kiosk's light is data nothing reads: M3.13 below.
> - The rule that a pattern cell is dropped when its context has no kind of that class lost
>   its only test when `menu_board` became the outdoor dodge. `test_obstacles` has it back, on
>   the real kit minus that one obstacle line.
- [x] **M3.12 Obstacle classes in code** (yours; Claude writes the tests): the game learns the
      M3.9 bands, so a pattern can ask for a hop or a hurdle instead of "something jumpable".
      Concepts: the class is still derived from the kit bounds against the jump, never authored
      in the kit (adding an obstacle stays a kit edit); a hop and a hurdle are both passable by
      jumping, so passability does not change, only which kinds a cell may draw.
      Proposed interface (no bodies):
      ```cpp
      // game/lane_occupancy.hpp: stronger kinds still win a cell, passable ones sort first
      enum class CellKind : std::uint8_t { Free, Hop, Hurdle, Dodge };
      // game/obstacles.hpp
      static constexpr float kHopMaxTop{0.75F}; // m; a jumpable top at or below is a hop
      /** Hop at or under kHopMaxTop, Hurdle up to `maxJumpTop`, Dodge above (m). */
      [[nodiscard]] static CellKind kindFor(const KitAsset& asset, float maxJumpTop) noexcept;
      // game/pattern.hpp: row glyphs `.` `j` `J` `D`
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
      Then **M4.8 Slide** extends the same enum with `Slide` and the glyph `S`: a `duct` (and the
      half-open `shutter`) with its underside at 1.1 m, which `json2kit.py --check` will hold to a
      slide band the same way.
> **2026-11-12 note (M3.12):** built as specified. `CellKind` is `Free, Hop, Hurdle, Dodge`,
> weakest first, with `isJumpable()` for the two a jump clears. `ObstacleField::kindFor` tests
> for Dodge first, so a jump tuned below the hop height turns a 0.5 m piece into a Dodge and
> not into a hop nobody can clear; a higher jump makes hurdles, never hops. The decision left
> open in the entry went the small way: `create` still asks only for something jumpable and
> something to dodge, and a pattern cell whose class has no kind is dropped, as a cell whose
> context has none already was.
> **2026-11-12 note (a fuller pattern set):** at the user's request, with the classes in.
> `assets/tuning.txt` goes from 6 patterns to 15 and the density from 0.12..0.3 to 0.22..0.5
> (also the defaults in `difficulty.hpp`). Three rules, written above the lines in the file
> and held by `test_obstacles`: one decision solves a pattern (a lane with no Dodge and at
> most one jump, because rows are metres and time halves at 16 m/s); the gap is 0.5 s after a
> pattern with no jump and at least the 0.6 s jump after one with a jump; no hurdle and no row
> mixing a Dodge with a jump is at home below 0.4, so the run opens on hops. New shapes:
> `hop_row` and `hurdle_row` (jump in any lane), `side_block` (two lanes shut), `split_row`
> (`jDj`), `forced_hop` (`DDj`). By the arithmetic a pattern comes about every 1.2 s at the
> start, where it was 1.7 s, and every 0.9 s at full speed; the densest ring holds 33 of the
> pool's 64 pieces. Not yet played: the weights and gaps are a first guess for M3.8 to tune.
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
> **2026-11-12 note (M3.13):** one helper in `game.cpp`, `gatherLight(asset, model, lights,
> count)`, used by the chunk placement loop and by `submitObstacles`, so a light is gathered
> the same way whoever placed the asset. The obstacle pass moved above the nearest-64 cut and
> `setPointLights`; draw order is the renderer's, so nothing else changed. `test_game` runs a
> ghost run of dodges until a kiosk stands ahead: its light is uploaded at the position plus
> the model-space offset, a kiosk retired to the pool goes dark, and the lights follow their
> pieces across an origin rebase. Not yet seen in a run.

Concepts: transform hierarchies (parent-first), sin phase offsets in a run cycle, object
pooling, interleaved vs separate vertex buffers.

## M4 — Rendering polish and bonuses

> **2026-11-12 note (docs folder):** the screenshots under `docs/progress/` and the Blender
> renders under `docs/kit/` left the tree, at the user's request: 19 MB of images that every
> asset change rewrote. `docs/` keeps the concept image only. The dated notes above and below
> still name those files; they are in git history, last at `217caf8`. `tools/blender_render.py`
> and `tools/preview.py` now write to `build/renders/`, which git ignores.

- [x] **M4.1 Distance fog** (linear, distance from the eye). Done when: no visible chunk edge on
      spawn.
> **2026-11-09 note (M4.1):** radial distance from the eye instead of view-space depth: the
> fragment shader already had `vWorldPos` for the lamps, so one `uCameraPosition` uniform does
> it and no view matrix is uploaded; the camera never turns, so the two look the same here. The
> fog color is the clear color (`uFogColor` is uploaded from `clearColor_`), so the 80 m clip and
> the 84 to 96 m spawn front both vanish into the background and the game-over tint fogs red for
> free. `Renderer::setFog(start, end)`, `Game::kFogStart` 35 m and `kFogEnd` 75 m under
> `kFarPlane`; the mix is the last operation in mesh.frag so emissive swatches fade too; the
> wireframe and HUD passes upload `kNoFog` (1e9) for both distances next to the zone and light
> count resets, else the HUD, drawn near the world origin, would fog out after 35 m of running.
> The divisor is guarded with `max(..., 1e-6)` for those passes.
- [x] **M4.2 Fixed timestep** (120 Hz accumulator, interpolated render).
      Done when: lane changes identical at 30 and 144 fps.
> **2026-11-10 note (M4.2):** the accumulator is `engine::FixedStep` next to `FrameTimer`, fed
> the clamped frame delta, so a stalled window runs at most six steps and `Game::update` keeps
> its plain `deltaTime` (every older test still drives it at 1/60). Two things the plan line
> did not name. Input: `pressed` flags are per poll, so a 144 fps frame with no step would drop
> a jump and a 30 fps frame would apply it four times; main keeps a pending `game::Input`
> through `mergeInput` (edges or-ed, orbit deltas added, zoom multiplied) and clears it after
> the first step. Blend: only the player's feet and the chase camera's eye and target are
> interpolated (`Game::camera(alpha)`, `render(renderer, alpha)`, both defaulting to 1); the
> cat is placed from the feet, the world is static, and rig poses and HUD text stay at step
> granularity (8 ms). `update` copies feet and camera before anything moves; `startRun` now
> sets the chase camera itself and resets the copy, so a restart is a cut, not a one-frame
> sweep from the game-over spot, and a fresh game no longer shows the default camera until its
> first update. The orbit camera is never blended. `tests/test_input.cpp` replays main's loop
> over a `Player`: x and y are bit-identical at 30, 60 and 144 fps.
- [ ] **M4.3 Instanced rendering** (per-instance `mat4`, divisor 1, `glDrawElementsInstanced`).
      The menu frame on 2026-11-12: 863 meshes submitted, 948 draw calls, 52 of them blended,
      96 VAO binds. A mesh with a blended tail needs two instanced draws, one per index range.
      Done when: draw calls fall to about one per distinct mesh, near today's 96 VAO binds,
      and the Debug frame time drops measurably.
- [ ] **M4.4 Shadow map** (ortho sun fitted to next 30 m, PCF 3×3, slope-scaled bias).
      Glass stays out of the shadow pass: draw `opaqueIndexCount()` only, and the sun reaches
      through windows and the skybridge roof for free.
      Done when: runner shadow follows the jump, no acne.
- [x] **M4.5 Origin rebasing** (shift z by 500 m once the player is
      500 m from the origin).
      Done when: no jitter after 30 minutes.
> **2026-11-11 note (M4.5):** the shift is `Game::kRebaseDistance`, 40 chunks = 480 m, not
> 500: every `zStart` stays on the 12 m grid of a fresh run and every sum stays exact, which
> the float `==` on `Obstacle::slotZEnd` needs. `Game::rebaseIfFar` runs in the Running branch
> after the two `tick` calls and before `camera_ = chaseCamera()`, so the inspector and game
> over never see one; it calls `rebaseOrigin(dz)` on the player, the track and both spawners
> and shifts the blend copy (`previousFeet_`, eye and target of `previousCamera_`).
> `distance()` is `rebasedMeters_ - player z`, zeroed in `startRun`. Considered and dropped:
> storing obstacles and coins as integers (chunk serial, cell, lane) so that only the player
> and the ring hold a float z; about ten times the code, a stale-serial window at recycle,
> and pops and the blend copy would still need the shift. The risk it answered, a stored z
> nobody shifts, is covered by tests instead: twin fields (rebased against unmoved) for track,
> obstacles and coins over 2 km and more, and a 1.6 km ghost run in test_game that fails on
> anything outside the ring's span, on a slot filled twice, on a step in distance, speed or
> score, and on a blend swept across the shift. Not pinned by a test: the z of a pop in
> flight (private, 0.15 s). The "no jitter after 30 minutes" check is by construction, the
> player never being more than 480 m from zero; nobody sat through a 30 minute run.
- [x] **M4.6 Post-process** (FBO, full-screen triangle, vignette, grade, optional outline).
      The framebuffer wraps the sky, opaque and glass passes; the wireframes and the HUD are
      drawn after the resolve. `engine::fullScreenTriangle()` already carries uv 0..2 for it.
> **2026-11-12 note (M4.6):** done out of the planned order, at the user's request, before the
> slide, instancing and shadows.
> - `engine::RenderTarget`: a framebuffer over an RGBA8 color texture and a 24-bit depth
>   texture, both clamped at the edge, depth sampled nearest. A depth texture and not a
>   renderbuffer, so the outline can read it later with no engine change. Five new GL entry
>   points, 54 in the table.
> - The frame is two parts. `beginFrame` makes the target, or remakes it at a new size, binds
>   and clears it. `endFrame` draws the sky and the lit list into it, then onto the window:
>   one triangle through `post.vert` / `post.frag`, then the wireframes and the HUD, which
>   the pass does not touch. The scene texture sits on unit 2; units 0 and 1 stay the palette
>   and the mask for the HUD.
> - `PostSettings` (vignette, saturation, contrast, tint) with neutral defaults, set through
>   `Renderer::setPost`. `post.frag` gives each uniform the same default as its initialiser.
>   `Game::kPost` is the game's look, 0.6 / 1.35 / 1.15; the inspect mode resets to neutral, so
>   the art pass sees the true palette.
> - Behavior change: a 0 x 0 framebuffer (a minimised window) used to draw a frame at aspect
>   1. There is no target of that size, so that frame now draws nothing and prints nothing.
> - Checked on the driver (OpenGL 4.1 Metal) with a scratch program: the target is complete,
>   the defaults reproduce the input exactly, and each effect matches the CPU within 0.002.
> - The first numbers, 0.35 / 1.15 / 1.05, were measurably there and invisible to the eye. A
>   rebuild per try is the wrong loop for a look: `post.*` keys in `tuning.txt` are the next
>   small step if the look is to be tuned by play.
> - Not done: the outline. It is M4.6c below.
- [x] **M4.6b Screens through the post pass.** `Game::kScreenDim` and `skyTintOf` go. The sky
      and the daylight zones are the run's in every state. A screen is a `PostSettings` chosen
      by state: darker and nearly gray behind the menu and the pause, gray then red behind
      game over, neutral while inspecting. No engine or shader change: `tint` is the dim.
      **Done when** the uploaded sky and zone values on a screen equal the run's, the post
      settings differ by state, and white text reads over a lamp and over a lit screen.
> **2026-11-12 note (M4.6b, why):** the daylight dim only reached what daylight lights. Point
> lights, emissive screens and glass kept their full strength behind the text, and the sky
> needed its own tint to follow. The post pass sees the finished picture, so one multiply
> covers all of it, and the HUD is drawn after the pass, so the text stays white.
> **2026-11-12 note (M4.6b, done):** `Game::postOf(state)` picks between `kPost`,
> `kScreenPost` (tint 0.45, saturation 0.3, vignette 0.8) and `kGameOverPost` (saturation 0,
> tint 0.6 / 0.15 / 0.15). Seen on the menu by day: the text reads. Pause, game over and a
> screen at night are covered by tests of what they upload, not by a look at the window.
- [x] **M4.6c Outline.** `post.frag` reads the scene's depth texture on a second unit,
      turns depth into eye distance, and darkens a pixel whose neighbors sit at a different
      distance. `PostSettings` gains the strength; the renderer binds the depth texture and
      uploads the texel size and the clip planes. The line fades out with the fog, so the far
      end of the track is not a tangle of lines. Glass writes no depth and gets no line.
      **Done when** obstacles and the runner carry a line against the floor and the sky, the
      line is gone by the fog's end, and strength 0 reproduces the picture exactly.
      Depth alone misses a crease between two faces at one distance. Normals would catch it
      and need a second color attachment; only if the depth line is not enough.
> **2026-11-13 note (M4.6c, done):**
> - `post.frag` reads five depths with `texelFetch`, turns each into metres with the frame's
>   clip planes, and takes the second difference over the centre's distance. A flat face gives
>   about 0.00001 there and a silhouette 0.05 and more; the line comes in between 0.02 and
>   0.06. It is mixed in before the grade, so a screen's tint darkens the lines too.
> - `PostSettings` gained `outline`, `outlineStart` and `outlineEnd` (0, 20 m, 45 m). The
>   renderer binds the depth texture on unit 3 and uploads the camera's planes each frame. No
>   new GL entry point. The game draws at 0.5 in every state and at 0 while inspecting.
> - Checked on the driver (OpenGL 4.1 Metal) with a scratch program and a known depth picture:
>   strength 0 changes no pixel, the lines match the CPU within 0.0024, a box at 55 m and the
>   open floor get none. Seen in a scratch build of the menu at strength 1: lines on benches,
>   trees, pillars, coins and the runner, none on the floor or at the far end.
> - Not seen: a run at 16 m/s, and the runner's limbs in motion, where lines inside the
>   figure may flicker with the threshold. Both go on the art pass list.
- [ ] **M4.6d Post keys in the tuning file.** `post.vignette`, `post.saturation`,
      `post.contrast`, `post.outline`, `post.outlineStart` and `post.outlineEnd` in
      `assets/tuning.txt`, read into a `PostSettings` member of `GameTuning` whose defaults
      are today's `Game::kPost`. They set the run's look. The two screen looks stay constants
      in the code and take their outline from the run's. No key for the tint: a run does not
      use one. As for every key, the file must equal the struct's defaults.
      **Done when** saving the file with another vignette changes the picture of a running
      game, with no restart, and a bad value prints one line and keeps the old look.
> **2026-11-13 note (M4.6d, why):** the first numbers of M4.6 were invisible and the outline
> went 0.3, then 0.5, each try a rebuild. The file already reloads on save.
- [ ] **M4.6e Fade between looks.** The change of look is a hard cut on the frame the state
      changes. `Game` keeps the settings it shows and eases them toward `postOf(state)` over
      about a quarter of a second, field by field, in `update`, which runs in every state.
      The inspect mode still snaps to neutral: it is a tool, not a screen.
      **Done when** pause, resume, game over and retry each blend in and out, and a test
      sees settings between the two looks on the frames after a change.
- [ ] **M4.6f Outline from normals** (optional). The depth line misses a crease between two
      faces at one distance, such as the front edges of a box seen from above. A second
      color attachment holds the view-space normal, `objects.frag` writes it, and `post.frag`
      draws a line where neighbors disagree. One new GL entry point, `glDrawBuffers`, and a
      third texture on the target. Only if the creases are missed in play.
- [x] **M4.7 Menu / pause / game-over** (mesh-text screens, best distance saved next to the exe).
> **2026-11-11 note (M4.7):** `GameState` is `Menu, Running, Paused, GameOver`; the game starts
> on the menu with the first run already loaded behind it, so confirm only flips the state and
> `--seed N` still plays seed N. One rule for Escape: one level up (inspect, then pause, then
> menu, then quit through `Game::quitRequested()`; main no longer reads the key). The switch in
> `update` handles one state per step and main's pending input is cleared after the first step,
> so one press is one transition even on a six-step frame, and the Space that starts or resumes
> is not also a jump. Input: `PlayInput` lost `restart` and gained `pause`; `MenuInput{confirm,
> back}` is new; the R key is no longer mapped. The inspector stays a mode on top of the state,
> not a fifth enum value: inspecting a game-over spot is a real combination and an enum value
> would need a return-state variable anyway. Text: `tools/digits.py` also writes 26 capitals on
> a 5 x 7 dot matrix into the digit cell (`assets/hud/letter_a..z.obj`), `Hud::drawText` centres
> a line of capitals and digits, and `game/screens.{hpp,cpp}` holds the three screens and their
> strings so game.cpp does not grow. Behind a screen the scene's brightness zones are scaled by
> `Game::kScreenDim` (0.35): white text on the pale floor was unreadable, and emissive swatches
> stay bright; the clear color also changes per state. Best distance: whole metres, raised in
> `endRun` only (a run abandoned from pause is no record), kept in `Game` as a number; main
> loads `best.txt` next to the executable through `app/best_distance` and saves when it grows.
> `Game` itself never touches the disk. On macOS the file will sit inside the bundle after
> M5.1 (`TODO(M5.1)` in main.cpp). The implementation was written by Claude on request
> ("finish this step for me") from the user's headers. Checked by eye: the menu only; pause and
> game over are covered by tests of what they submit, not by a look at the window.
- [ ] **M4.8 Slide** (Down → 0.8 m AABB for 0.5 s). After M3.12: `CellKind` gains `Slide` and
      the patterns the glyph `S`. Assets, Claude's: a `duct` with its underside at 1.1 m, the
      half-open `shutter`, and a slide band in `json2kit.py --check` beside hop, hurdle and dodge.
      Done when: a row of `S` cells is passable only by sliding, and a jump into it ends the run.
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
> **2026-11-12 note (M4.10a, how it got here):** four designs were weighed. (1) The first
> brief kept the M3.7b room level and raised it to the daylight where that was brighter: the
> smallest change, kept every seed, but not a model. (2) One level for the whole picture from
> the openings around the player: dropped, a bright hall ahead would look as dark as the
> corridor the player stands in, so no light at the end of the tunnel; light belongs to the
> place, not to the viewer. (3) Fixed-length cells along z with interpolation, a row of light
> probes: postponed. Every chunk is 12 m (`ChunkPrefab::kLength`), the factor is a share and so
> independent of length, the vertex shader already blends zone edges over 4 m, cells along z
> give stripes across the corridor because a zone knows nothing about x, and M4.4 will put
> sunlight where it lands; cheap to add later (4 m cells, 27 zones, the cap raised to 32).
> (4) What was built: the user's three rules, evaluated per slot. Consequences taken with it:
> the generator's per-slot light level is gone (`GeneratorTuning::lightLevels`, `ChunkPick`,
> `PlacedChunk::lightLevel`, the `generator.lightLevels` key): dimming a closed room's lamps
> would leave its obstacles in the dark, and variety now comes from the prefabs' own factors.
> Its draw went with it, so a pick is one draw and every seed lays a different track than
> before; nothing depended on old seeds but the tests. `nextChunk` returns the prefab pointer.
> `wall_glass` and `wall_window` as point lights was dropped too: daylight through glass is
> rule 2, and 12 lights a chunk would eat the 64-light cap. `straight` lost its `start` tag,
> so every run opens with `entrance` three times, one behind the camera.
> Looked at in play by the user and accepted at `light.floor` 0.15. A pool with no flat
> `start` chunk falls back to the whole pool, stairs included; pinned in test_generator, not
> rejected at load.
- [ ] **M4.11 Sky**: procedural, no cubemap (six painted textures would clash with the palette).
  - [x] **a. Gradient sky.** A full-screen triangle in its own shader program
        (`sky.vert`/`sky.frag`), drawn first with the depth test off; color from the view ray's
        height: ground haze, horizon, zenith. No assets. Done when: `entrance`, `sky_walk` and
        the glass of `open_space` show sky, and fogged geometry melts into it.
  - [ ] **b. Skyline backdrop** (later). Low-poly tower and temple silhouettes from
        `kitgen.py` in their own pass, larger far plane, a parallax factor so they drift.
        It is also what the glass walls and the window walls will show: today only sky.
  - Pitfalls: indoors the corridor's end fades to the horizon color, orange at dusk: decide
    whether that reads as haze. From `sky_walk` the camera looks down: the gradient continues
    below the horizon.
> **2026-11-12 note (M4.11a with M4.10b):** built as one step, because the sky colors, the fog
> color and the outside light level have to move together. One number drives all of them: the
> time of day, 0 midnight to 1 with 0.5 noon. `game::skyAt(timeOfDay)` blends four keyframes
> (night, dawn, day, dusk; constants in sky.cpp) linearly and returns the three sky colors and
> the outside level in one `SkyState`; `Game::render` hands the colors to
> `Renderer::setSky`, the renderer fogs toward `sky.horizon`, and the zones use
> `light.outside * sky.outside`, so `light.outside` now means the level at noon. The clock
> (`Game::timeOfDay`) advances only in the Running step, at `dt / sky.dayLength`, wraps at
> midnight and restarts at `sky.startTime` with every run; a day length of 0 stops it. The
> night keyframe keeps the outside level at 0.25, above `light.floor`, because the outdoor
> chunks have no lamps. Deviations from the plan line: drawn first with the depth test off,
> not at maximum depth, which needs no `DepthFunc` in the GL loader; fog toward the horizon
> color, not toward the sky color in the fragment's direction, which keeps `objects.frag`
> free of the gradient and is exact where far geometry sits, at the horizon; no sun disc yet;
> the state tints are not a renderer uniform but a multiplier `Game` applies to the three
> colors (grey on the menu and pause, red on game over, none while inspecting), and the four
> clear-color constants and `Renderer::setClearColor` are gone, the clear color being the
> horizon. The view ray is the screen corner unprojected on the far plane minus the same
> corner on the near plane, through `uInverseViewProjection` (`math::inverse`, identity when
> singular), left unnormalised so it interpolates linearly. `mesh.vert`/`mesh.frag` were
> renamed `objects.vert`/`objects.frag` by the user. The two sky shaders were written by
> Claude on request ("write shaders for me") and checked on the real driver with a scratch
> program: compiled, no uncovered pixel, within 8-bit rounding of the same gradient on the CPU.
> `fullScreenTriangle()` carries uv 0..2 so M4.6 can sample a texture with it.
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
> **2026-11-12 note (M4.12, the data side):** the assets are ready before the code.
> - The mask's green channel is opacity: 255 on every swatch and on empty cells, 76 on `glass`
>   (`OPACITY = {"glass": 0.3}` in `kitgen.py`). Red is unchanged, so nothing looks different
>   until the shader reads green. Emissive swatches are now (255, 255, 0), not white.
> - Mixed meshes take the index-range route, not the two-pass discard: `kitgen.py` writes the
>   opaque faces first, then `usemtl glass`, then the blended faces. `wall_glass` is 216 + 36
>   indices, `railing` and `turnstile` end in 36 and 72. The cost is one loader change after
>   all: `parseObj` must record where the `usemtl glass` range starts. The gain is no `discard`,
>   no second draw of the opaque part, and no flag to carry from `kit.txt` to the renderer.
> - The file keeps the name `emissive_light_mask`; it now holds two facts.
>
> **2026-11-12 note (M4.12, done):** as built.
> - `parseObj` marks the faces after `usemtl glass` as `MeshData::blendedIndexCount`; another
>   material after it is an error. `Mesh` exposes `opaqueIndexCount()` and `blendedIndexCount()`.
> - `Renderer::endFrame` draws the lit list twice: `IndexRange::Opaque`, then
>   `IndexRange::Blended` with `GL_BLEND` on, `SRC_ALPHA / ONE_MINUS_SRC_ALPHA` and depth writes
>   off, from the byte offset of the tail. An item with an empty range is skipped before any
>   bind or uniform. `FrameStats::blendedDraws` counts the second pass; the stats line prints it.
> - `objects.frag`: alpha is `mix(opacity, 0.85, (1 - facing)^3)`. The ceiling can sit below 1
>   because only glass faces are ever drawn with blending on; alpha on opaque faces is ignored.
> - No sort, as planned. Seen on screen only at the menu: trees show through the entrance
>   chunk's side panes. `open_space`, the railing and the turnstile at night are not yet looked at.
> **2026-11-12 note (window walls):** the pane of `wall_window` was the emissive `screen_glow`,
> left as "a separate decision" above. It is `glass` now, at the user's request, so six meshes
> carry a blended tail: `wall_glass`, `wall_window`, `railing`, `turnstile`, `speed_gate`,
> `bridge_roof`. One swatch changed in `kitgen.py`; no code did. Its `envelope` stays 0.4
> open, so no daylight factor moved. Sixteen placements change look, in `desk_area`,
> `straight`, `narrow_corridor` and `thai_area`. Behind those panes there is only sky, so a
> window is bright by day and dark at night until M4.11b puts a skyline there. The menu
> frame went from 48 to 52 blended draws, so the panes do reach the glass pass; not yet seen
> in a run.
- [ ] **M4.13 Multisampled window.** No backend asks for multisampling, so the HUD glyphs'
      45 degree cuts are stair-stepped. Ask for 4 samples in each pixel format: Cocoa
      (`NSOpenGLPFASampleBuffers`, `NSOpenGLPFASamples`), WGL (`WGL_SAMPLE_BUFFERS_ARB`,
      `WGL_SAMPLES_ARB`), GLX (`GLX_SAMPLE_BUFFERS`, `GLX_SAMPLES`), and fall back to none
      when the format is refused. This smooths what is drawn onto the window: the HUD and the
      wireframes. The scene lives in the off-screen target and stays as it is. A multisampled
      target is a separate decision: it needs a resolve blit, and the outline reads depth.
      **Done when** the glyph diagonals are smooth on all three OSes and a machine without
      multisampling still opens a window.
- [ ] **M4.14 HUD image** (optional; absorbed by M4.18a on 2026-11-13). One call for a textured quad in the HUD pass, for a
      painted title or icons. Needs an alpha source, since the BMP loader reads 24 bits: a
      second BMP as coverage, like the mask, or 32-bit support. Blending on for that draw.
      Text stays glyph meshes: they are sharp at any size and the font is the logo's grid.
> **2026-11-13 note (interface as textures, decided against):** asked whether to redo the
> interface as pictures drawn inside the post pass. No on both halves. The post pass filters
> one picture; text that changes each frame would need a second target and a composite,
> which is the HUD pass with one more step, and anything drawn inside the pass would be
> graded and vignetted. Bitmaps are sharp at one size only. M4.14 is what remains of the
> idea, and M4.13 fixes the one visible flaw of the meshes.
- [ ] **M4.15 Runner v3 rig** (code yours; assets, tests and renders Claude's). The concept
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
        parts from the kit and updates `test_character`. **Done when** the all-zero pose stands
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
> **2026-11-13 note (M4.15b, the approach):** the legs are solved, not curve-fitted. Each
> foot follows a path relative to the hips: while planted, a straight line on the floor moving
> back at exactly the ground speed; in the swing, an arc. Two-bone inverse kinematics (the law
> of cosines) turns the ankle's position into the thigh and knee angles. A thigh on a sine
> slides the planted foot about 9 cm each way at a 35 degree swing, so the sines above cannot
> meet the 5 cm check; with the path, the slip is zero by construction and the knee's fold in
> the swing and its give in mid-stance fall out of the geometry. A scratch prototype with
> stride 3.2 m, contact 0.5 m, foot lift 0.28 m and the hips riding 3 to 6 cm low gave: slip
> 0, knee 7 degrees at contact, 47 at mid-stance, 117 at mid-swing. The stride doubles from
> 1.6 m: at 8 m/s that is 5 steps a second, not 10, with a flight phase between contacts.
> Left out: the pelvis yaw. `CharacterPose` has no field for it and the chest twist carries
> the counter-rotation. Added: a stand-to-run weight, so the menu shows a standing runner.
> **2026-11-13 note (M4.15b, as built):**
> - `solveLeg(thigh, shin, forward, down)` is the two-bone solver, a free function so the
>   tests call it directly. `legAt` and `runPose` in `character.cpp` hold the foot path and
>   the body curves; `joints()` blends standing into the run by `runWeight()`, then toward the
>   jump pose.
> - The swing is a cubic that leaves the ground and meets it again at the ground's own speed,
>   so the foot trails after it lifts and reaches past its landing point. An eased line from
>   back to front was tried first: correct, but the feet never got far apart and it read as a
>   trot.
> - The phase is 0 as the left foot lands. `kStrideLength` is 3.2 m, `kContactLength` 0.5 m.
>   `kLegSwing` is gone: the leg angles come out of the solver.
> - The pelvis lean turns the legs with it, so the thigh joint is the solver's angle less the
>   lean, and the foot gives back thigh and knee to keep a planted sole level.
> - The arms and the chest turn against the legs on one cosine; the elbow closes as its arm
>   comes forward. The head gives both leans back; the twist on a leaned spine leaves the
>   gaze a tenth of a degree off level.
> - Measured by the tests: a planted sole moves under 5 mm along the track through a contact,
>   at 8 and 16 m/s, and stays within 2 mm of the floor. Knee 7 degrees at contact, 47 in
>   mid-stance, over 100 in the swing. No foot goes through the floor anywhere in the cycle.
> - One sharp moment remains: a knee leaving a fully straight leg bends about four degrees in
>   a two-thousandth of a cycle. It is continuous, and the natural look of a leg unlocking.
> - Seen: a strip of eight poses drawn from the real rig's matrices, from the side and from
>   behind. Not seen: the game itself at speed, which is the first done-when and yours to judge.
      - [x] **M4.15c Easing and secondary motion.** The jump blend goes through smoothstep, not a
        straight line. A jump in four beats: a crouch on take-off (anticipation, about 0.08 s),
        the tuck rising to the apex, legs reaching down on the way down, and a landing squash
        (knees dip, hips drop 6 cm, back on a critically damped spring in about 0.15 s). A
        lane change rolls the chest into the turn by the lateral speed, and the head follows
        on a spring, so it lags and settles. One critically damped spring helper serves both
        (Claude tests it for frame-rate independence). **Done when** the landing and the lane
        change visibly settle instead of snapping, at 30, 60 and 144 fps alike.
> **2026-11-13 note (M4.15c, as built):**
> - `math::Spring` (`engine/math/spring.hpp`): a critically damped spring stepped with the
>   exact solution of its equation, so 30, 60 and 144 steps a second give the same motion.
>   `kick(peak, rate)` is a push that carries the value `peak` away before it comes back.
>   `math::smoothstep` is the S-curve both pose blends now go through.
> - The jump is three keys, the launch, the tuck and the reach, each given as where the hips
>   and the feet are and solved with the leg solver. The vertical speed over the take-off
>   speed picks between them: `lerp(tuck, launch or reach, rise * rise)`.
> - One spring is the hips' dip: pushed 3 cm at take-off and 6 cm at landing. It lowers the
>   hips under every pose, and the solver bends the knees to keep the feet where they are.
>   That is both the anticipation and the landing squash. The game cannot hold the jump back
>   for a crouch, so the take-off dip plays over the first frames in the air.
> - Two springs are the lean: the chest toward the sideways speed, capped at 14 degrees, and
>   the head following the chest at half the rate. `CharacterPose` gained `roll` and
>   `headRoll`, nineteen fields now.
> - `update` takes a `CharacterMotion`: distance, sideways speed, the rise, the state. The
>   game fills it in `advanceRun`.
> - Deviation: the tuck lifts the soles 16 and 24 cm over the feet point and no more. The
>   reference pose lifts them 55 cm, which would promise a clearance the collision box, which
>   stands on the feet point, does not have.
> - Known: for three 120 Hz steps after landing a toe or a heel is up to 2 cm in the floor.
>   The air pose and the run are mixed angle by angle there, and a leg between two bent poses
>   is a little longer than either.
> - Seen: a strip of twelve poses through a jump, drawn from the real rig. Not seen: the game.
      - [ ] **M4.15d Slide pose** (after M4.8). The `slide` reference pose, hips at 0.32 m,
        blended in and out over 0.1 s with the same smoothstep. **Done when** the runner's
        silhouette fits under the 0.8 m slide box for the whole slide.
      - [x] **M4.15e Fall** (added 2026-11-13). A crash plays a fall instead of freezing the
        run pose. The runner is knocked back, never forward: the obstacle is ahead, the track
        behind is empty, and the chase camera looks from behind. Four keys as targets, like
        the jump's, on a clock of seconds since the hit: **impact** (the hips stop, the chest
        and the head go on), **recoil** (the arms up, the hips falling back), **seat** (the
        hips on the floor behind the feet, the hands back) and **slump** (the chest and the
        head hanging). The hips' drop accelerates and stops dead, and the `dip_` spring gives
        the bounce. The feet are held by `solveLeg`. New: `CharacterPose::shift` (hips behind
        the feet point), `CharacterMotion::crashed`, `CharacterRig::fallTime()`, and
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
> **2026-11-13 note (M4.15e, as built):** written by Claude at the user's request ("implement
> this step for me"), the same day it was asked for.
> - The beats are at 0.07, 0.22, 0.42 and 1.0 s. The first is a blend from the joints at the
>   hit, fast and then held; the others blend the keys' targets and solve the legs.
> - The hips are not in the keys. They follow one arc: back at a steady speed to `kFallShift`
>   0.72 m, down as the square of the time. So the recoil is no stop on their way.
> - Deviation: the rebound is a closed form of the clock, `kSeatBounce * x * exp(1 - x)`, not
>   a kick on `dip_`. A dip goes down, and the seat is already on the floor.
> - Deviation: no `kSeatHeight`. The seated hip height follows the pelvis' tilt from two
>   numbers of the mesh, `kSeatDepth` and `kSeatBack`, and a test ties both to the OBJ.
> - Deviation: in the impact the legs are solved again from where the feet were, not mixed
>   angle by angle. Mixed, a foot went 3 cm under the floor for 25 ms. Solved, a leg that was
>   straight buckles with a square root's steep start, which the continuity test allows for.
> - Deviation: the slump does not keep the hands on the floor. They touch it as the seat
>   lands, then the arms drape outside the legs. So the "hands within 1 cm" check is gone:
>   nothing above the seat touches anything, and the breath can move all of it.
> - The breath is deeper than first proposed, so it shows from the chase camera: the chest
>   turns 6 degrees each way while panting and 3.5 at rest, which moves the shoulders 4.5 cm.
>   The arms give 0.8 of it back and shrug by half of it; the head gives half back, 0.6
>   radians of the clock late. The clock adds up the rate of each step's middle, and only the
>   part of a step after the seat counts, so 30 and 1000 steps a second agree.
> - A crash in the air: `Player::fall` cuts the rise and brings the feet point down, and the
>   rig's clock waits at the recoil until it is. `player_.update` would not do: its lane ease
>   would carry the body sideways into what it hit.
> - Seated, every vertex is behind the feet point by 5 cm. The fall reaches no further ahead
>   than the run did at the hit.
> - Seen: two strips of the real fall, from the side and from behind. Not seen: the game,
>   where only the menu can be reached without playing.
> **2026-11-14 note (M4.15e, the tests checked):** the code of the fall was broken on purpose 48
> ways in a scratch copy, one at a time, to see which breakages the tests notice. 47 were
> caught. One passed: on the game-over screen the rig was not told whether the player is in
> the air, which is what holds the fall's clock at the recoil until a crash in mid-jump has
> come down. `test_game` now checks that: eight frames after the touchdown the hips are still
> coming down, six more and they rest. A second finding: with gravity removed from
> `Player::update` three loops in `test_player` and four in `test_game` waited for a landing
> that never came. They are bounded now, so a broken integrator fails in seconds instead of
> hanging the job.
> **2026-11-13 note (M4.15a, done):**
> - `CharacterSkeleton` holds the ten sockets, and `fromKit` prints one line per missing one:
>   `game: runner_thigh has no 'knee' attach line`.
> - A pose is data: `SidePose` (six angles a side) inside `CharacterPose` (lift, pelvis, chest,
>   twist, head, left, right), with a `lerp` over all seventeen floats.
> - `pose(feet, joints)` walks the tree and knows nothing of running; `joints()` is the motion,
>   and `pose(feet)` is the two together. The two-argument form is what the tests feed the
>   reference poses through, and what M4.15d will call with the slide.
> - The motion is still v2's: thighs and upper arms on one sine, the bob as `lift`, the jump
>   pose all zero. One change of behavior: the bob now fades out in a jump with the rest.
> - The four `char_*` meshes and their five sockets are gone from the kit: 85 meshes, 9,428
>   triangles, 12 attach points. `blender_render.py` and `preview.py` place the v3 runner.
> - Tests: the all-zero pose puts both soles on the floor exactly; every joint stays closed in
>   the rest, run, jump and slide reference poses; each angle turns the way its comment says;
>   each joint moves only the parts below it. Eleven deliberate bugs in a scratch copy (signs,
>   rotation order, a wrong parent, a wrong socket, a dropped field) were all caught.
> - Seen on the menu: the v3 runner stands on the floor. Not seen: the straight-limbed swing
>   in a run, which M4.15b replaces anyway.
> **2026-11-13 note (M4.15 assets):** generated by `tools/kit_runner.py` (imported last by
> `kitgen.py`) from the concept sheet in `docs/42run_concept.png`: top bun, oversized hoodie
> with a small 42 on the chest and a big one on the back, striped sleeves, teal headphones,
> a teal crossbody pouch, baggy cuffed cargo joggers, chunky sneakers. 9 meshes, about 2,440
> triangles, against about 350 for the v2 runner. The v2 parts stayed until M4.15a landed, so the
> game was unchanged by the assets alone.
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
      - [x] **M4.16a Hierarchy.** `CompanionRig::Part` grows from 3 to 18; `CatSkeleton` reads
        the thirteen sockets (`fromKit` prints which one is missing, as the runner's does); a
        `CatPose` struct (hips and chest pitch, head pitch and yaw, per side the three front and
        the three hind angles, the three tail links and the tail sweep) with a `lerp`, so a pose
        is data. `pose(feet, joints)` walks the tree: each part is its parent's matrix times
        `T(socket) * R(joint)`, the root `T(feet + (0, 0.22 + bob, 0)) * Ry(180°) * Rx(hips)`,
        the tail root `T(tail) * Rz(sweep) * Rx(base)`. The current motion carries over (bob,
        head nod, tail wag as the sweep, the lane lag). Claude then drops the v1 `cat_*` parts
        from the kit and updates `test_companion`. **Done when** the all-zero pose stands with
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
> **2026-11-13 note (M4.16a to d, as built):** written by Claude at the
> user's request, in one sitting.
> - One mechanism carries all four parts. A pose is given as targets: how high the hips ride,
>   how the spine is pitched, where the head looks and where the four paws are. The leg angles
>   are solved from that with the runner's `solveLeg`, the front legs through its mirror image,
>   since an elbow points back where a knee points forward. Two sets of targets blend into a
>   third that still stands on the floor, so the stand, the sit and the gallop need no special
>   cases between them.
> - The spine moves the shoulders, so a front paw's place is given against the shoulder's place
>   at rest and the solver is told where the spine has carried the shoulder to. A planted
>   front paw stays put while the back arches over it.
> - The gallop is a half-bound on one phase: the front paws land at 0 and 0.1 of the cycle, the
>   hind pair at 0.5 and 0.53, each planted for a tenth of it, with a gathered and a stretched
>   flight between. The paws use the runner's path. Stride 1.4 m, contact 0.14 m: 5.7 cycles a
>   second at 8 m/s, and a paw is down for 18 ms.
> - The sit is the reference pose's numbers as targets: hips 13 cm down and pitched 45 degrees
>   back. The front paws slide 3 cm back as it sits, because the shoulders come back with the
>   spine and the kitten is placed by its hips.
> - The turn and the tail are six `math::Spring`s. The body yaws toward the sideways speed, the
>   head toward how far the target lane still is and on a faster spring, so it leads. Each tail
>   link chases its angle on a softer spring than the one before.
> - Deviations from the entry above. The tail's targets hold against the hips' rock itself, not
>   its rate, and the sweep trails the sideways speed, not the acceleration: both are exact at
>   any step where a rate taken by difference is not. `CatPose` has a `yaw` for the whole body
>   and no separate yaw for hips and chest. The old bob, nod and clock wag did not carry over
>   as they were: the gallop replaces the first two and the wag is the idle sweep.
> - The three `cat_*` meshes and their two sockets left the kit: 94 meshes, 12,010 triangles,
>   23 attach points. The game draws 18 kitten parts where it drew 3: 976 draws on the menu.
> - Measured by the tests, on the real meshes where it says fur: a planted sole moves under
>   3 mm through a contact at 3, 8 and 16 m/s; nothing of the fur is more than 1 cm under the
>   floor anywhere in the gallop or the blend into it; seated, the paws and the rump are on the
>   floor and nothing sinks on the way down or up. 32 deliberate bugs in a scratch copy, all
>   caught after two cases were added.
> - Seen: a strip of twelve poses drawn from the real rig. Not seen: the game.
> **2026-11-13 note (M4.16 assets):** generated by `tools/kit_cat.py` (imported by `kitgen.py`
> after the runner, sharing its loft helpers) from the concept sheet's companion. 12 meshes,
> 2,726 triangles, against 112 for the v1 cat: kit 97 meshes, 12,154 triangles, 25 attach
> points. In the stand pose the kitten is 0.53 m to the ear tips and 0.43 m from nose to rump,
> about the v1 cat's size, with a kitten's big head on a shorter body. The v1 parts stay until
> M4.16a lands, so the game is unchanged by the assets alone. No new swatch: the fur is
> `cat`, the chest, belly and muzzle `chair_black`, the socks `tea_cream`, the eyes `gold`
> (the sheet's amber, where `cat_eye` is a yellow-green), the inner ears `hair`, the nose
> `terracotta`. Drawn as parts, it costs 18 draws and 12 mesh binds where the v1 cat costs 3.
- [ ] **M4.17 Interface v2** (code yours; the font tool, the atlas, tests and docs Claude's).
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
      - [ ] **M4.17d Run HUD in the new font** (optional). The distance and the coins in the
        top right with their labels. The glyph meshes of `assets/hud/` go once nothing draws
        them.
      - [ ] **M4.17e Menu shot** (optional). On the menu the camera stands in front of the
        runner, so she faces the player to the right of the panel with the kitten at her
        feet, as in the mockup. Needs an idle pose.
> **2026-11-13 note (M4.17, two earlier decisions reversed):** the note under M4.14 kept text
> as glyph meshes and the interface out of textures. The mockups ask for small mixed-case
> text, down to 2 canvas units, which is 22 pixels at 1080p. A mesh has no smoothing there
> without multisampling, and a bitmap is sharp at one size only. A distance field is neither:
> one atlas, smooth at every size, and the same per-pixel distance draws the panels, the
> cut corners and the outlines. So the interface gets one quad shader for shapes, text and
> pictures. The HUD pass stays where it is, after the post pass, untouched by the grade.
> M4.13 matters less after this: only the wireframes and what is left of the glyph meshes
> gain from it.
> **2026-11-14 note (M4.17a, as built):** the pass, `UiQuad`, `unitQuad` and `setVec4` are the
> user's. The two shaders were written by Claude at the user's request ("write ui shaders for
> me"), and so were the comments on the passes.
> - `endFrame` is now six private passes in call order: sky, objects, post, wireframes,
>   interface, HUD. Each one's comment says which GL state it leaves for the next.
> - The quads draw onto the window after the wireframes and under the glyphs, with a fourth
>   program, blending on, on one unit quad bound once. Nine uniforms: `uProjectionMatrix` and
>   `uPixel` once a frame, then `uRect`, `uFillLeft`, `uFillRight`, `uBorder`, `uCut`,
>   `uBorderWidth` and `uRadius` per quad. A quad is one draw call in the stats.
> - `setVec4` goes through `Uniform4fv` with a count of 1, so the loader gained no entry.
> - Deviation from the brief: the outline is not a `mix` of the border and the fill. That
>   tints the edge pixels with the border colour even at width 0. The fill covers the inner
>   coverage and the outline the ring between the two; they are summed by alpha and the
>   colour is divided back out, because the pass blends with straight alpha.
> - The shape is half a pixel smaller than its quad, so the outer half of the edge ramp is
>   not clipped. The radius and the cuts are clamped to the short half-side.
> - Known limit: two translucent quads that share an edge show a one-pixel seam, each
>   covering half of the shared pixel. The mockups' panel is a solid part and a fade side by
>   side; overlap them by 0.2 units, or give `UiQuad` a gradient that starts partway in M4.17c.
> - Bad input needs no guard: a zero size draws nothing and a negative one is culled.
> - Seen: the mockup's panel, both buttons, the chips, the separator and the avatar frame,
>   plus five stress shapes, in one window on a retina display, in a scratch copy. Not seen
>   by Claude: 1280 x 720 and 3840 x 2160, and any driver but macOS.
> - Tests: two cases in `test_renderer` for the pass, one in `test_primitives`, `setVec4` in
>   `test_shader`. The pass was broken 26 ways in a scratch copy and the tests caught all 26.
> **2026-11-14 note (M4.17b, as built):** the engine side and the glyph branch of `ui.frag` are
> the user's. `tools/fontgen.py`, the atlas and the metrics are Claude's. Of `Font`, the user
> wrote the interface and the skeleton; the parsing, `width` and `draw` were written by Claude at
> the user's request ("finish font parsing for me", "finish draw for me").
> - Deviation: `Font` lives in `src/engine/`, not in `src/game/`. It knows nothing of the game.
> - Deviation: `UiQuad` has no separate glyph mode with its own shader path. It has a
>   `source`, `Shape` or `Glyph`, and the two differ in one number: where the distance to the
>   edge comes from. Everything after it is shared, so text takes an outline and a weight from
>   the same code as a rectangle.
> - The distance: `(0.5 - value) * 2 * spread - weight` texels, times the quad's width over the
>   cell's width in texels, which is canvas units per texel. Without that last factor the edge
>   is soft at one size and jagged at another.
> - The spread is `Renderer::kUiAtlasSpread`, uploaded once a frame, not a constant in the
>   GLSL. `Font::parse` refuses a file whose spread differs, so the atlas and the shader
>   cannot drift apart unseen.
> - One face, SemiBold. A lighter or bolder one is a `weight` in em, about 0.02 each way; the
>   stems are 0.11 em wide. No kerning.
> - Text is sized by the height of a capital, as `Hud::drawText` is. A capital is 0.7012 em.
> - The atlas is on texture unit 4, linear. The palette and the mask stay nearest.
> - `Game` loads the font and nothing draws with it yet: that is M4.17c.
> - Seen: the mockup's menu strings with rulers on the baseline, the cap height and the
>   measured end, in one window on a retina display, in a scratch copy. Sharp at capitals of
>   1.7 and of 16 units. Not seen by Claude: 1280 x 720 and 3840 x 2160, and any driver but
>   macOS.
> - Tests: `tests/test_font.cpp`, and the atlas' unit, filter and uniforms in `test_renderer`.
>   The parser was broken 35 ways in a scratch copy and the pen 37 ways. All were caught but
>   one equivalent change and one that does not compile.
> **2026-11-14 note (M4.17c, as built):** written by Claude at the user's request ("implement
> step for me").
> - `game::screens` draws with `engine::Font` and `submitUi`. A screen is eight shapes (the
>   panel's two parts, the separator's two, two buttons, two key chips) and one quad per inked
>   character. The words, the colours and the grid are constants in `screens.hpp`.
> - The run's meter, still glyph meshes, is drawn while running only. A screen shows the
>   distance and the coins on its panel. The inspector's walk through a stopped run keeps it.
> - Numbers get a comma between thousands: `groupedNumber` and `metersText`, into a fixed
>   buffer. `metersLine` and the capital-only prompts are gone.
> - Deviation from the mockups: one grid for the lower half of all three screens, where the
>   mockups differ by a unit or two. The game over keeps a higher label row of its own,
>   because its distance is taller than the other numbers and would grow up through them.
> - Deviation: the headings are smaller than in the mockups. Barlow Condensed is wider than
>   the mockups' face, and at their sizes "42RUN" and "GAME OVER" ran off the solid part of the
>   panel. Capitals of 14.3, 10 and 8.2 units.
> - The second column starts at a fixed x, or four units right of the first number when that
>   is long, so "12,345 m" does not run into the coins.
> - No best yet: the menu shows no "PERSONAL BEST". A record: "NEW BEST" in the accent, in
>   place of the best line.
> - The post looks behind the screens are lighter. The panel carries the text, so the picture
>   beside it keeps its colour: tint 0.7 and saturation 0.9 behind the menu and the pause, a
>   lean to red at half saturation behind the game over.
> - The panel's two parts overlap by 0.2 units, the seam M4.17a's note warns of.
> - The top-left corner is free for the portrait and the bubble of M4.18.
> - Seen: the three screens and a record, each forced in a scratch copy, in one window on a
>   retina display, beside their mockups. Not seen by Claude: 4:3, 21:9, 1280 x 720 and
>   3840 x 2160, where the tests say the layout does not change, and the screens reached by
>   playing.
> **2026-11-14 note (M4.17c, the keys):** asked for by the user after seeing the screens, and
> written by Claude ("do it for me"). Space alone confirms: start, resume, retry. Escape
> pauses a run and resumes it from the pause, and does nothing on the menu or on game over. Q
> quits from every screen: the menu, a pause and a game over. In a run it does nothing. So
> the menu is seen once, when the game starts: nothing leads back to it, and `Game::enterMenu`
> is gone. Enter is left to the inspector's next slot. For that the platform has a `Q` key in
> its three backends, `MenuInput` a third edge, `resume`, and the key chips read "Space" and
> "Q". The Win32 and X11 mappings are built and tested by CI only: nobody has pressed Q there.
> **2026-11-15 note (M4.17b, the atlas' resolution):** the user saw artifacts in the N of the
> title: blunt notches where the diagonal meets the stems. One distance per texel cannot hold a
> corner sharper than the texels are fine, and the title is drawn at 290 pixels to the em from
> an atlas of 64 texels to the em. `tools/fontgen.py` now builds 128 texels to the em, in a
> 1024 x 1024 atlas, 3 MB. A probe that draws the N as the shader does, beside the true
> outline, counts 83 pixels off by more than a quarter at 64 texels and 17 at 128. The spread
> stays 8 texels, the renderer's constant, so no engine code changed; it is a sixteenth of an
> em now, which still covers a weight of 0.02 em and text down to an em of 16 pixels. Not
> taken: a multi-channel field, which keeps corners sharp at any size but needs an outline
> tracer in the tool and a median in the shader. Not seen on screen by Claude: the capture
> could not bring the game's window in front of a full-screen editor.
- [ ] **M4.18 Story: portraits and speech bubbles** (code yours; the atlas tool, the first
      draft of the lines, tests and docs Claude's). The runner is Mint, a 42 Bangkok student
      late for her evaluation. Her face and a speech bubble sit in the top left corner and
      comment on the run. No ending: the run never reaches the evaluation. The kitten is
      Norminet.
      - [ ] **M4.18a Portraits.** `tools/portraits.py` (Claude's) packs the eight paintings in
        `docs/portraits/` into `assets/images/portraits.bmp`, four by two at 256 pixels:
        FOCUS, GRIN, OUCH, PANIC, SMUG, TEARY, WOW, YIKES. A picture mode on `UiQuad` reads
        a rectangle of a texture and masks it with the quad's own shape, so the cut corners
        need no alpha channel and the 24-bit loader is enough. **Done when** each face
        shows in a cut-corner frame.
      - [ ] **M4.18b Bubble.** The framed face, the bubble with its tail and one cut corner,
        the name in the accent and the line in cream, as on the pause and game-over
        mockups. The frame and the bubble take the screen's accent. First with one fixed
        line per screen. **Done when** the pause and game-over screens match their mockups'
        top left corner.
      - [ ] **M4.18c Narrator.** `assets/story.txt`: one line per entry with its event, its
        face and its text. `Narrator` picks a line when something happens: the run starts,
        every 250 m, a row of coins taken, the speed stepping up, a near miss, the crash, a
        new best, the pause, the menu. A line stays about three seconds in a run, with a
        cooldown and no line twice in a row; the choice follows the run's seed, so a run
        replays the same. In a run the face is smaller than on a screen. **Done when** a
        run shows a line at its start, at a milestone and at the crash, and two runs of one
        seed show the same lines.
      - [ ] **M4.18d Near miss.** An obstacle passed in the next lane, or cleared by a jump
        with little to spare, raises the event the narrator reads. **Done when** a scripted
        run that clears a hurdle by 5 cm raises it once and a clean lane does not.
> **2026-11-13 note (M4.18, the look):** the eight faces are the user's final paintings, sent
> the same day, 1024 pixels each, opaque with a flat background that carries the mood. They
> replace the eight sprites of the first concept. The bubble is the mockups' dark panel with
> an accent outline, not the white "logo cut" panel chosen earlier.
> **2026-11-12 note (order, revised):** with M4.10 to M4.12 done, the order of everything
> still open is the list in "What is next" at the top of this file. The note below is how
> the three got ahead of the rest.
> **2026-11-12 note (order):** M4.10, M4.11 and M4.12 go before the remaining M4 steps, at the
> user's request: daylight first (data only, no shader change), then the sky, then glass, which
> needs the sky behind it. M4.8 slide, M4.3 instancing, M4.4 shadows and M4.6 post-process
> follow. M4.12 and M4.6 both add a pass to the frame; M4.12 comes first, so M4.6 wraps it.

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
- [x] A set inspired by the architectural elements of the campus — the 42 Bangkok kit: 94 meshes and twelve chunk prefabs (`entrance`, `straight`, `desk_area`, `open_space`, `narrow_corridor`, `thai_area`, `sky_walk`, `stairs`, `stairs_down`, and from the campus photos `food_arcade`, `parking`, `gate_lobby`), the only set the game plays on since M3.2; glass walls, the sky and daylight per room in M4.10 to M4.12. The M3.8 art pass is still open
- [x] A character in the foreground that can move laterally and jump — `Player`: eased lane changes, derived-gravity jump (M2.2); a rigged runner in place of the box since M3.3
- [x] Obstacles to avoid and to jump over, otherwise the game stops — AABB test of the player box against the spawned obstacles (`ObstacleField::hit`), `endRun()` on a hit, Enter or Space retries (M2.6, M2.7, M3.6, M4.7)
- [x] A distance meter — `Hud::drawDistance`, seven-segment glyphs in an orthographic pass (M2.8)

Technical constraints:

- [x] Binary is called `42run`, produced by a compilation mechanism (Makefile-like) — CMake presets plus a `Makefile` wrapper (`make`, `make test`, `make run`, `make re`)
- [x] Modern OpenGL ≥ 4.0 with shaders — 4.1 core profile on all three OSes, `#version 410 core` (M0, M1.3)
- [x] Meshes created or loaded by own code — own OBJ parser (`engine/obj.*`), procedural unit cube and HUD glyphs (M1.5, M2.6, M2.8)
- [x] Own shaders — `assets/shaders/objects.vert|frag` (Lambert + toon ramp, point lights, fog, glass alpha) and `sky.vert|frag`, hot reload (M1.3, M1.8, M3.7, M4.1, M4.11, M4.12)
- [x] OpenGL API used directly, no library on top of it — own function loader (`engine/gl/`), every call through it, no glad/GLEW (M1.1)
- [x] Own transformation matrices — `math::Mat4`, `translate/rotate/scale/perspective/orthographic/lookAt/inverse` (M1.2)
- [x] Windowing/events library only (here: none — native OS APIs) — Cocoa, Win32, X11/GLX backends in `src/platform/` (M0)
- [x] No gameplay library — collision, generator, track, player are all in `src/game/`
- [x] Image loading: only single-format libraries (here: own BMP loader) — `engine/bmp.*` (M1.7)
- [x] Playable on the cluster computers — macOS native build; Linux X11/GLX build smoke-tested in CI under llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`, 4.1 core); verify on a cluster iMac before the defence

Bonus is only evaluated if the mandatory part is perfect.
