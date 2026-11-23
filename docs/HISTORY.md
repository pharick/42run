# 42run: as-built notes

The dated notes that used to sit under the steps of [PLAN.md](../PLAN.md): how each step was
really built, where it left its plan line, and why. They moved here on 2026-11-15 so the plan
shows what is still to do. The text of each note is unchanged and the order is the plan's:
milestone, then step, then the notes as they stood under it.

How to read them:

- A note speaks from its own date. Later notes overrule earlier ones, and four early ones are
  marked below as overruled.
- "This file", "above", "below" and "the lines above" mean PLAN.md as it stood then: the step's
  own entry is in the plan under the same number.
- Notes written before 2026-10-24 use the old `engine/<name>/<name>.hpp` paths.
- Screenshots under `docs/progress/` and renders under `docs/kit/` that notes name left the
  tree on 2026-11-12; they are in git history, last at `217caf8`.

New notes go here, under the step's heading, newest last.

Overruled since they were written:

- **M4.7, the screens and the keys** (2026-11-12): the Escape ladder, `Hud::drawText` and
  `kScreenDim`. Replaced by the M4.17c notes: panels in the interface font, Space confirms,
  Escape pauses and resumes, Q quits from every screen.
- **M4.1, the fog colour** (2026-11-09): the fog comes from the sky's horizon since M4.11a,
  and `mesh.frag` is `objects.frag`.
- **M4, the docs folder** (2026-11-12): `docs/` also holds the interface mockups and the
  eight portraits since 2026-11-13.
- **M4.17a, "nine uniforms"** (2026-11-14): `ui.frag` reads thirteen since the glyph branch
  of M4.17b.

## General

**2026-11-12 note (revision):** this section and "What is next" are new. The sections from
"How to use this plan" to "Build system" were rewritten to the code as built: who writes
what, the fixed decisions, the layout, the platform interface and the main loop. The October
text is in git history at `d4b55b6`. Every milestone entry and dated note below is unchanged
history, except the open entries, whose text was brought up to date.

**2026-10-24 note (layout):** `src/engine/` was flattened: only `gl/` and `math/` keep a
subdirectory (a real group with its own namespace); every other header/source pair sits at the engine
root (`engine/shader.hpp`, `engine/renderer.hpp`, ...). Rule: a subdirectory needs three or more related
files or its own namespace. Dated notes written before this use the old `engine/<name>/<name>.hpp` paths.

**2026-11-23 note (the school's computers):** `make` on the 42 school's Ubuntu 22.04, where
nothing can be installed, stopped four times in a row. CMake 3.22 read neither the presets
(schema 6) nor `CMakeLists.txt` (3.26). There is no Ninja. `c++` and `g++` are both Clang 15,
which lacks parenthesised aggregate init (P0960, Clang 16), so every `math::Vec3(x, y, z)`
failed. With the `g++-12` installed next to it, the release build's `-O2` turned GCC
false positives (`-Wnull-dereference`, `-Wmismatched-new-delete`) in six test files into
errors. Since then: CMake ≥ 3.22 and presets schema 3, with the asset copy in
`cmake/copy_assets.cmake` (`file(COPY)`, timestamps kept) instead of
`copy_directory_if_different`. The Makefile configures Make where Ninja is missing, and on
Linux it gives a new build directory the first compiler that compiles a P0960 probe (`g++-12`
there). `cmake/compiler.cmake` stops the configure with one message on a compiler without
P0960. The tests read files through `rdbuf` or `engine::readTextFile`, look a quad up once,
index with `at()` where GCC imagines an empty vector, and silence the mismatch in
`alloc_counter.hpp` for GCC only. Checked with CMake 3.22.1 + Make (AppleClang) and Homebrew
GCC 12.5 in release (stub backend): both build and pass the 56 tests. Not yet tried on a school computer.

## M0 — Repo, build skeleton, blank window

### M0.1

**2026-10-17 note:** asset kit v0.2 imported. The generator scripts live in `tools/`, the generated
files (46 OBJ, `palette.png`, `kit.json`, `chunks.json`, kit `README.md`) in `assets/`, and the
reference renders + concept board in `docs/kit/`. The kit has **46** meshes, not 49 (M3.1 adjusted).

### M0.4 macOS backend

**2026-10-17 note:** M0.7 and M0.8 are done on the Mac right after M0.4; M0.5 (NixOS VM) and
M0.6 (Windows) follow as separate sessions on those machines. M0.7's test reads `assets/kit.json`
because `palette.bmp` only exists after M1.7.

**2026-10-18 note (M0.5):** the Fedora VM's GPU path is virgl (Mesa, 4.0 core max), so the 4.1 request is
refused there; `LIBGL_ALWAYS_SOFTWARE=1` (llvmpipe, 4.6 core) is the VM dev setting. Open decision for
M1.3: stay at 4.1 / `#version 410` (plan) or drop to 4.0 / `#version 400`, which the subject allows and
would run hardware-accelerated in the VM.

### M0.6 Windows backend

**2026-10-18 note:** the Linux VM is Fedora (not NixOS); packages via dnf, see README at M0.10.


**2026-10-18 note:** tests use Catch2 v3 (amalgamated pair vendored in `third_party/catch2/`, test-only)
and Claude Code writes all of them; the user writes the code under test.


**2026-10-17 note:** the fs helpers live in `src/platform/fs/` (`fs.hpp`, `fs_posix.cpp`, `fs_win.cpp`);
`readFile` is portable standard C++ and lives in `engine/io.{hpp,cpp}` instead of the platform layer.

## M1 — Graphics foundation

### M1.3 Shader class

**2026-10-20 note (M1.3):** GL version decision closed: stay at 4.1 / `#version 410 core`; all three
targets already give 4.1 and dropping to 4.0 only buys hardware virgl in one VM. The class is
`engine::ShaderProgram` (`src/engine/shader/`). Its done-when (bad shader prints the GLSL log with the
file name, old program survives, no rebuild every frame) is proven by `tests/test_shader.cpp` against a
fake GL table; the first real-driver run is M1.4, where the first `.vert`/`.frag` exist.

### M1.4 First triangle

**2026-10-20 note (M1.4):** done on all three OSes (`docs/progress/m1/*-triangle.png`; the macOS
`-reloaded` one is after a live edit of `triangle.frag`). Added on the way: `--frames N`
(exit after N frames) and a Linux CI smoke step that runs the game under Xvfb + llvmpipe, so every push
compiles the real GLSL; Debug builds read `assets/` from the source tree (`RUN_DEV_ASSET_DIR`) so hot
reload sees edits, Release and the tests keep the exe-relative copy.

### M1.5 Mesh + OBJ loader

**2026-10-22 note (M1.5):** split into `engine/mesh/obj.*` (CPU: `Vertex`, `MeshData`, `parseObj`/`loadObj`)
and `engine/mesh/mesh.*` (GPU `Mesh`), so the parser is unit-tested without a context. desk.obj's
"32 vertices" are the `v` lines; after v/vt/vn deduplication it is 96 GPU vertices / 144 indices.
The kit's meshes moved to `assets/models/` (+ `palette.mtl`), kit.json and the Python tools follow.
`tests/test_obj.cpp` also drives `Mesh` through the fake GL table.

### M1.6 Camera

**2026-10-23 note (M1.6):** `engine/camera/`: `Camera {position, target, up, fovY, zNear, zFar}` with
`view()/projection(aspect)/viewProjection(aspect)`, and `OrbitCamera {target, distance, yaw, pitch}` for the
debug orbit (yaw 0 / pitch 0 = behind the target on +Z; pitch clamped to +-89 deg). Mouse input added to the
platform layer on all three backends: `InputState::mouse` = position (window points, top-left origin),
per-poll dx/dy/scroll, left/right button. Grab convention in main: the desk follows the mouse.
`tests/test_camera.cpp` covers both structs.

### M1.7 BMP loader + Texture

**2026-10-23 note (M1.7):** `engine/texture/bmp.*` (`Image` = tight RGB, bottom row first; `parseBmp` on a
byte span, `loadBmp`) and `engine/texture/texture.*` (`Texture`: GL_RGB8, UNPACK_ALIGNMENT 1, GL_NEAREST,
clamp, `bind(unit)`). Textures live in `assets/images/`; `tools/png2bmp.py` writes `palette.bmp` from the
kit's `palette.png` (Pillow, 24-bit BI_RGB). `tests/test_bmp.cpp`: hand-built BMPs incl. padding and a
non-54 offset, nine rejection cases, the palette's swatch colors, Texture through fake GL.

### M1.8 Lighting

**2026-10-24 note (M1.8):** `math::normalMatrix(model)` = transpose(inverse) of the linear part as a Mat4
(GLSL takes `mat3()` of it), falling back to the linear part for a singular model. `engine/lighting/lighting.hpp`
(header-only): `DirectionalLight`, `kDefaultLight` = normalize(0.4, 0.8, 0.45) so axis-aligned kit faces hit
all three bands at once, ramp constants and `toonRamp()` as the CPU mirror of `mesh.frag`. Shaders take
`uModelMatrix` / `uViewProjectionMatrix` / `uNormalMatrix` / `uLightDirection`; main spins `spirit_house`
with `rotateY(steady_clock seconds)`. Build fix: the exe-relative `assets/` copy is now its own `run_assets`
target (`copy_directory_if_different`, CMake >= 3.26) so asset-only edits refresh what the tests read.
`tests/test_lighting.cpp`: normalMatrix under rotation / translation / non-uniform scale / singular, ramp
plateaus, the light, spirit_house bands under seven rotations, shader-text contract.
Screenshot: `docs/progress/m1/macos-spirit-house-toon.png`.

### M1.9 Renderer skeleton

**2026-10-24 note (M1.9):** `engine/renderer/renderer.*`: `Renderer::create(assetRoot)` owns the mesh
shader program and the palette texture; `beginFrame(w, h, camera)` (viewport, clear color, depth +
cull, shader hot-reload poll, aspect falls back to 1 on a 0-height framebuffer), `submitMesh(mesh, model)`
(named `submitMesh`, not `submit`; stores `const Mesh*`, so meshes must outlive and not move before
`endFrame`), `endFrame()` sorts by VAO id, uploads per-frame uniforms once and model + normal matrix per
item, binds each VAO once per run and returns `FrameStats{submitted, drawCalls, vaoBinds}`.
`setClearColor` / `setLight` for the two per-scene knobs. main draws a 20 x 10 desk grid and prints
ms/frame + stats once a second: 8.3 ms/frame (the 120 Hz vsync cap on the dev Mac), 200 draws,
1 VAO bind. `tests/test_renderer.cpp` drives the renderer through a fake GL table (real asset shaders
and palette, inline meshes): frame setup, sorting, uniform frequency, stats, empty/discarded frames.
Screenshot: `docs/progress/m1/macos-200-desks.png`.

## M2 — Ugly but complete 42run

### M2.1 Game skeleton

**2026-10-24 note (M2.1):** `game/game.*`: `Game::create(assetRoot)` (move-only, owns its meshes and
`Camera`), `update(dt, Input)`, `render(Renderer&) const` (submit only; main calls begin/endFrame),
`state()`, `runTime()` (advances only while Running, frozen on GameOver), `endRun()`, `restart()`.
`game::Input` is a struct of edge-triggered *actions* (left, right, jump, restart) that main maps from
`InputState` (R or Enter = restart), so the game never sees key codes and tests build input by hand;
restart input is honoured in GameOver only. The "Timer" is `engine/frame_timer/` `FrameTimer`: takes
`Platform::now()` readings, returns dt clamped to [0, 1/20 s], unclamped `elapsedSeconds()`. main is
now the plan's loop (platform, gl::load, Renderer, Game, FrameTimer, stats once a second via the
platform clock). Placeholder scene: the M1.9 desk grid spinning with `runTime`. Tests:
`test_frame_timer.cpp`, `test_game.cpp` (fake GL; first test to link the game library). Concept art
lives in `docs/42run_concept.png`.

### M2.2 Player on lanes

**2026-10-24 note (M2.2):** `game/player.*`: `PlayerTuning {laneWidth, laneEase, jumpHeight, jumpDuration}`
with gravity `8h/T^2` and take-off speed `4h/T` derived; `Player::update(dt, Input)` steps the lane
(clamped to -1..1, mid-air allowed), jumps only when grounded, semi-implicit Euler, lands by clamping
to y = 0 while falling (so a zero-length frame cannot eat a jump), exact exponential easing. `Player::kSize`
= 0.5 x 1.7 x 0.4 is the M2.6 AABB; the visual is `box.obj` scaled to it. `game/input.hpp` holds `Input`.
Game owns the plan camera (frozen on GameOver) and a static 3-lane strip of `floor_tile_a` from z = +6 to
-18; z does not move yet (M2.3). Tests: `test_player.cpp` (clamping, frame-rate-independent easing,
apex/airtime at 60 and 120 Hz, landing exactness, no double jump), `test_game.cpp` extended (plan camera,
player box model matrix). Video: `docs/progress/m2/macos-player-move.mov`.

### M2.3 Endless track

**2026-10-24 note (M2.3):** `game/track.*`: `Chunk {zStart}` covers `[zStart, zStart + 12)`; `Track` is a
fixed `std::array` of 9 slots with a head index (1 behind the player, 8 ahead = 96 m, min 90 m visible),
`update(playerZ)` recycles the head slot to `frontZ() - 12` while its low edge is more than 6 m behind
the player (`while`, returns the count), `covers(z)` loops the slots. `Player::moveForward(distance)`
(z -= distance; forward is -Z); `Game::kSpeed` = 8 m/s constant until M2.9. Camera `zFar` = 80 m
(`Game::kFarPlane`), asserted <= the shortest visible track so the far end never pops. Floor: 6 x 6
tiles per chunk, `floor_tile_a`/`_b` checkered by `(row + col)` parity. `ShaderProgram::set*` take
`std::string_view` with a transparent-hash cache so a cache hit allocates nothing. Numbers: 400
recycles / 10 min at 120 Hz, 0 heap allocations over 600 full frames, 325 draws, 3 VAO binds, 120 Hz
cap. Tests: `test_track.cpp` (layout, recycle timing, big jumps, reset, ten simulated minutes),
`test_game.cpp` (run + restart, far-plane invariant, global `operator new` counter), `test_player.cpp`
(`moveForward`). Video: `docs/progress/m2/macos-track.mov`.

### M2.4 Chunk format + loader

**2026-10-25 note (M2.4):** the format is OBJ-style keyword lines instead of `key:` headers: `tag <word>`
(one per line), `exitY <n>`, `ceilingY <n>`, `place <asset> <x> <y> <z> <rotY> <scale>`, full-line `#`
comments; chunk-local z in [-12, 0] with 0 at the entry edge (world z = `Chunk::zEnd() + local z`).
`tools/json2chunk.py` writes the eight prefabs from `chunks.json` plus `cube_empty` / `cube_slalom` /
`cube_wall` (916 placements in 11 files) and re-validates them. `game/chunk.*`: `Placement`, `ChunkPrefab`
(`hasTag`), `parseChunk` / `loadChunk` returning `ChunkParseResult {data, error}` with compiler-style
`name:line: message` errors; one `parseLine` per statement. The line/token/number helpers moved from
obj.cpp into `engine/parsing.hpp` (header-only) and no stream is involved: `nextLine` on a string_view is
the getline. Same step: every diagnostic in the tree now follows the convention in CLAUDE.md
(`<source>[:line]: message`, lower-case, OS reason in parentheses, no duplicate prints up the layers).
`tests/test_chunk.cpp`: grammar, defaults, CRLF/tabs, twelve rejection cases with `name:line`, all
eleven files cross-checked against `assets/models/`.

### M2.5 Generator

**2026-10-25 note (M2.5):** `game/generator.*`: `ChunkLibrary` owns the loaded prefabs (`loadDirectory`
sorted by file name, `withTag`, `find`); `Generator(pool, seed, GeneratorRules)` filters the pool in place
each call (start phase: `start` chunks only; after a `feature` chunk: no `feature`; empty filter falls back
to the whole pool) and picks with `rng() % n` so a seed replays identically on every platform; no
allocation after construction. `Track::Chunk::data` points at the prefab; `reset(Generator&)` /
`update(z, Generator&)` fill the slots. `Game::create(assetRoot, seed)` builds the `cube`-tagged pool
(the kit prefabs join in M3 once their meshes load), prints `game: seed N`, and `render` now walks the
placements (`box`, `floor_tile_a/b` via `meshFor`; others skipped). Restart uses `seed + 1`, so a session
is a pure function of its first seed. main: `--seed N` / `--frames N` / `--help` via a small `parseArgs`;
default seed from `std::random_device`. Renderer reserves its draw list so varying submit counts don't
allocate. Tests: `test_generator.cpp` (library, determinism incl. a pinned first pick for seed 5489,
start / feature rules, fallbacks, zero allocations), `test_track.cpp` (data in the slots), `test_game.cpp`
(cube pool, same seed same track after 300 m, restart = seed + 1 and replayable).

### M2.6 Collision

**2026-10-25 note (M2.6):** `assets/kit.txt` (from `tools/json2kit.py`): one line per asset with file,
triangle count, bounds and collider kind (none / box / sphere r); the same table feeds the M3.1 mesh
registry. `game/kit.*` parses it; `ChunkLibrary::resolveAssets(kit)` turns placement names into
`const KitAsset*` once. `game/collision.*`: `Aabb::overlaps` is strict (touching faces miss, so a
landing on a box top is a graze), `intersects(Aabb, Sphere)` by closest point, `placementAabb` = bounds
scaled about the pivot, the four xz corners rotated about Y and enclosed (exact at multiples of 90°),
translated to `(x, y, chunk.zEnd() + z)`; `playerAabb` = `Player::kSize` shrunk by a 4 cm skin;
`findHit` over `Track::chunkAt(z)` and the next chunk, first Box collider wins, no allocation. Hit ->
`endRun()` (M2.7 adds the rest). The slot behind the player eats the generator's first pick, so Game
uses `startChunks = 3` for two obstacle-free chunks ahead. F1 (`Input::toggleDebug`) draws every nearby
collider and the player box as wireframes: `Renderer::submitWireframe`, drawn after the solids with
`glPolygonMode(GL_LINE)`, culling and depth test off (x-ray, so the skinned player box shows inside its
solid). Tests: `test_kit.cpp`, `test_collision.cpp` (overlap, sphere, rotation/scale, player box, the
PLAN scenarios, next-chunk hit, zero allocations, `chunkAt`), `test_renderer.cpp` (wireframe pass
order and state restore), `test_game.cpp` (passive run dies on the first cube for four seeds, jump the
bar and dodge the wall with a found seed, F1 toggles the overlay). Screenshot:
`docs/progress/m2/macos-collision.png`.

### M2.7 Game over + restart

**2026-10-26 note (M2.7):** mostly already in place since M2.1-M2.6 (hit -> `endRun()`, no movement or
camera update in GameOver, `runTime` frozen, R/Enter -> `restart()` with `seed + 1`). Added: `endRun` is
idempotent and prints `game: over after N m, seed S (R or Enter to restart)` once; `Game::distance()`
(metres, for the M2.8 meter); the game-over tell is the clear color (`kGameOverClearColor` via
`Renderer::setClearColor` each frame) because a fallen player box lies below the camera's view and a
HUD only arrives in M2.8. Tests (`test_game.cpp`): GameOver ignores lane/jump input and keeps player,
camera and run time frozen while F1 still toggles; the clear color differs per state and returns on
restart; ten endRun/restart cycles allocate zero bytes (global `operator new` counter) and each leaves a
full cube track, the player at the origin and the seed advanced by one.

### M2.8 Distance meter

**2026-10-27 note (M2.8):** `tools/digits.py` writes `assets/hud/digit_0..9.obj` + `digit_m.obj`
(seven-segment quads, 0.6 x 1 cell, +Z normal, white-swatch UV; outside `models/` since they are not kit
assets). Renderer: `endFrame` refactored into passes over one `drawList()` helper (solids, wireframe
overlay, HUD); `submitHud` draws last with `orthographic(0, 100*aspect, 0, 100)` on a 100-unit canvas
(`kHudHeight`, `hudWidth()`), depth test off, `FrameStats::hudElements`. `game/hud.*`: `Hud::load`,
`digitsOf` (units first, clamps to 0 and to nine nines), `layout` (the `m` at the top-right anchor,
digits one `kAdvance` to the left each) and `drawDistance`; `Game` draws `distance()` in both states.
The world light shades the glyphs at the middle band (81 % white) until M3.6's emissive mask. Tests:
`test_hud.cpp` (glyph meshes flat/white/CCW with the expected triangle counts, load, layout counts and
positions), `test_renderer.cpp` (HUD pass order, ortho upload, depth off/on, per-frame list),
`test_game.cpp` (2 / 3 glyphs by distance, kept on game over, reset on restart; zero allocations).

### M2.9 Difficulty curve

**2026-10-27 note (M2.9):** `game/difficulty.hpp` (header-only, constexpr): `Difficulty {baseSpeed 8,
maxSpeed 16, rampDistance 600, easyShareStart 0.5, easyShareEnd 0}` with `progressAt` / `speedAt` /
`easyShareAt` as functions of distance run (12 m/s at ~30 s, the cap at ~52 s from a standing start).
Density via tags: `Generator::setEasyShare(e)` forces a `start`-tagged pick with probability e after
the start phase, drawn as `rng() % 1000` and only when e > 0, so share 0 replays every old seed
bit for bit; the share is reset to `easyShareAt(0)` at every run start so a session stays a pure
function of its first seed. `Game`: `speed_ = speedAt(distance())` once per frame (`speed()`), the
move is sub-stepped to `kMaxStep` = 0.3 m with the collision check per step (16 m/s at the 1/20 s
clamp is 0.8 m, more than the low bar's depth). Tests: `test_difficulty.cpp`, `test_generator.cpp`
(share 0 unchanged, share 1 / 0.5 statistics, schedules replay, no allocation), `test_game.cpp`
(speed follows the curve, frozen on game over, reset on restart; sub-stepping catches the bar at the
clamped dt; restart replay with the share reset). Playtest: a practised run ended at 619 m (~53 s), so a
first-timer lands inside 30-60 s. Screenshot: `docs/progress/m2/macos-difficulty-619m.png`.

### M2.10 Gate review

**2026-10-27 note (M2.10):** appendix ticked line by line with the feature behind each (see below). One
line stays open by design: "inspired by the architectural elements of the campus" is M3's job, M2 plays
on cubes as planned. Added a `Makefile` wrapper over the presets (`make`, `make debug`, `make test`,
`make run`, `make clean/fclean/re`) for the "Makefile-like" constraint, refreshed README.md (status,
controls, flags), verified the Release preset runs with the copied assets. Tagged `v0.2-mandatory`.

### M2.11 Housekeeping

**2026-10-27 note (M2.11):** codebase audit before M3 (readability, structure, redundancy); the
findings and the three-tier plan live in the session plan, this is tier 1. `engine::readFile(path, ec)`
and `readTextFile` are silent and report through `std::error_code`; `readFileError` spells the one
message `"<path>: cannot read file (<reason>)"`; `engine::parseError` formats every `<name>:<line>: <msg>`
and `parsing.hpp` gained a binary section (`readU16/U32/I32`, from bmp.cpp). `Mesh::draw` and
`Track::kChunkLength` (duplicate of `ChunkPrefab::kLength`) removed. Missing direct includes added after a
one-shot `misc-include-cleaner` run. Tests: `tests/support/fake_gl.hpp` and `alloc_counter.hpp` replace
the per-file fake GL tables and allocation counters (about 370 lines), `run_add_test(... ASSETS)`
replaces the `add_dependencies` repeats, CI lint runs `json2chunk.py --check` / `json2kit.py --check`.
Tier 2 (RAII `release()`, Track loop dedupe, camera rig constants, `ChunkData` -> `ChunkPrefab`,
`engine/primitives.hpp`) follows as M2.12; tier 3 (header split, `namespace platform`) deferred to the M4 gate.

### M2.12 Housekeeping

**2026-10-27 note (M2.12):** tier 2 of the audit. `Mesh`/`Texture`/`ShaderProgram` free through a
private `release()` (destructor, move-assign, shader reload). `Track::update`/`reset` overloads share
private `advance`/`refill`. `shader.cpp` reads shader and program logs through one `infoLog`.
`Hud::layout` takes the digits as a span and `digitsOf` is public; this exposed and fixed the all-nines
clamp (`999'999'999.0F` is not a float, it rounded to ten digits). `FrameTimer` owns the `--frames`
limit (`frameLimitReached`), main's own counter is gone. Camera rig numbers are `Game::kCamera*`
constants; `Renderer::clearColor_` defaults to black (the game sets it every frame). `loadDirectory`
is a plain loop (sorted by filename, as before). `ChunkData` -> `ChunkPrefab`, `Chunk::data` ->
`Chunk::prefab`. `unitCube()` moved from game.cpp to `engine/primitives.*` with `test_primitives`.
Follow-up: `Chunk` (the Track ring slot) -> `PlacedChunk`, so the name pairs with `ChunkPrefab` and
no longer suggests it lives in chunk.hpp.

### M2.13 main.cpp split

**2026-10-27 note (M2.13):** `src/app/` is a static library the executable links (app -> engine, never
platform or game): `app::parseArgs` returns `OptionsParseResult` (options or a `main: ...` error string,
the caller prints it and `kUsage`); `app::FrameReporter::tick(now, stats)` returns the once-a-second
stats line as an optional string, main prints it. `engine::parseNumber<T>` in parsing.hpp is the one
`from_chars` body; `parseInt`/`parseFloat` wrap it. main.cpp is the loop plus wiring. Tests:
`test_options`, `test_frame_reporter`, `test_parsing` (the text primitives on their own).

### M2.14 Comment convention

**2026-10-27 note (M2.14):** survey of all 58 files under src/ found four comment shapes and most of
game/ and platform/ undocumented. Convention (CLAUDE.md): `/** */` above the declaration in the header,
one line when it fits else block form, third person, every type gets a line, functions when the
signature does not tell the whole story (units, null, lifetime, order, printing, allocation), fields
and constants take a trailing `// unit`, everything else stays `//`. Applied by Claude, reviewed per
header. No tool enforces it; clang-format only wraps at 100 columns.

## M3 — Art integration

**2026-10-28 note:** M3.3 (track frames, 90° turns) inserted after the prefab chunks because it is the
same mechanism as the stairs' `exit_y` (a chunk changes the track frame at its exit) and everything
later composes with that frame: rig, collectibles, obstacles, fog, shadow fitting, origin rebasing.
Former M3.3-M3.8 are now M3.4-M3.9.

**2026-10-30 note:** turns dropped again, not needed for the gameplay; the track stays straight
along -z and the elevation profile from M3.2 is the only per-chunk frame change. The original
numbering M3.3-M3.8 is restored.

### M3.1 Asset registry

**2026-10-30 note (M3.1):** `game/mesh_registry.*`: `MeshRegistry::load(kit, assetRoot)` uploads every
kit asset in kit order, so a `MeshId` is the asset's kit position; names resolve by linear scan (only at
resolve time), no hash map. `Placement::meshId` is set next to `kitAsset` by
`ChunkLibrary::resolveAssets(kit, meshes)`, so `Game::render` is an index lookup and `meshFor` plus
the three hard-coded meshes are gone; the player still draws the kit's `box` (`playerMeshId_`) until
M3.3. The triangle column in kit.txt is not checked at runtime (a stale table is a data bug, not a
launch failure); `test_mesh_registry` cross-checks it against the OBJ files instead. Release:
`game: loaded 46 meshes, 3628 triangles in 2.3 ms`.

### M3.2 Prefab chunks

**2026-10-30 note (M3.2):** the floor is a track-space profile. `.chunk` gains `ramp <z> <length>`
(`ChunkPrefab::rampZ/rampLength`, `floorAt(localZ)`: 0 before the ramp, linear to `exitY` over it;
`exitY` without a ramp stays a step at the far edge). `PlacedChunk::baseY` accumulates the previous
slot's `exitY` in `refill`/`advance`; `Track::floorAt(z)`; `Player::setGround` (grounded follows,
airborne lands, the landing check uses the floor instead of 0); `placementAabb(..., chunkBaseY)` and
`render` add `baseY`; the camera rides the floor under the player, not the player's y. The pool is
`withTag("kit")`: `tools/json2chunk.py` tags every chunks.json prefab `kit`, writes `ramp -4 2` into
stairs, tags `straight` as a second `start` chunk and derives `stairs_down` by mirroring `stairs`
(exit -1, `ramp -6 2`); the three cube chunks stay as test fixtures. Chunk-local z is `z - zEnd()`:
`zStart` is the far (-z) edge, `zEnd()` the entry edge the player crosses first (the M2.14 comments
had this backwards). Deferred: a lane-0 run cannot reach `stairs_down`'s ramp (barrier at local -3) and
the outer lanes graze the railings of `sky_walk`/`stairs`/`stairs_down` by 1 cm; both are M3.6/M3.8
data fixes, listed under M3.6. Railings fixed the same day: the 18 `railing` placements in sky_walk and
stairs were laid across the track (`rot_y` 0/180, spanning x = ±2.2..±4.2 and grazing the outer lanes);
the kit note says along the edges, so they are now `rot_y` ±90 at x = ±3.2, a continuous balustrade
that clears the lanes by 0.95 m. `Renderer::kDefaultDrawListCapacity` (1024) is below the worst frame
of nine kit slots (up to 9 x 134 + 1 draws). `entrance` lost its two shut `door` meshes, which
blocked the camera for 0.4 s every pass; its doorway is now 6 m (glass panels at x = ±4/±6/±8,
pillars at ±4.2). `--ghost` (`Game::setGhost`) turns collisions off for playtesting while the track
is not yet solvable; a session setting that survives restarts, F1 still outlines the obstacles.

### M3.3 Character rig

**2026-11-01 note (M3.3):** the sockets travel through the kit, not the code: `tools/json2kit.py`
emits `attach <asset> <point> <x> <y> <z>` lines after each asset (char_torso's five, cat_body's
neck and tail for M3.4), `Kit::load` parses them (`Kit::attach(asset, point)`, `attachments()`;
an attach line must follow its asset's line). `game/character.*`: `Skeleton::fromKit` (nullopt
when a socket is missing, `Game::create` prints the kit path), `CharacterRig` with
`update(dt, distanceDelta, state)` (phase is distance-driven, 2π per `kStrideLength` 1.6 m,
frozen in the air; jump weight blends at 15/s) and `pose(feet)` returning six `Mat4` by `Part`
(`root = T(feet + (0, 0.8 + bob, 0)) * Ry(180°)`, limbs `root * T(socket) * Rx(angle)`, legs ±35°,
arms ∓30°, bob 0.03 m upward only, jump pose = limbs hanging straight, a tuck constant can replace
the 0 later). `Game` holds the rig and a `Part`-indexed mesh table (`char_arm`/`char_leg` shared
left and right); the renderer sorts by mesh, so the six parts cost four VAO binds. `kBoxMeshSize`
and the `box` lookup are gone. Tests: `test_character` (sockets, standing pose, cycle, swing,
bob, jump blend, reset, no allocation), `test_kit` and `test_game` extended.

### M3.4 Cat companion

**2026-11-02 note (M3.4):** `game/companion.*`: `CatSkeleton::fromKit` (cat_body's neck and tail
sockets, already in kit.txt since M3.3) and `CompanionRig` with `update(dt, distanceDelta, playerX)`
and `pose(floorY, z)`. The lane follow is the same exponential approach as the player's lane ease,
time constant `kLaneLag` 0.08 s, so it is frame-rate independent; `reset(playerX)` snaps. The bob
is distance-driven (`kStrideLength` 0.8 m, `kBob` 0.02 m upward only), the head nods with it, the
tail wags on a clock (`kTailRate` 8 rad/s, `kTailSwing` 35° about z) and keeps wagging on the
game-over screen. The cat stands at `player.x - 0.65`, `player.z + 0.3`, on `Track::floorAt` of
its own z (15 cm below the player half way up the stairs), never jumps, has no collider.
`Game::render` submits both rigs through one `submitParts` helper. Tests: `test_companion`;
test_game checks the three cat draws, the lag and the snap, and the stairs floor.

### M3.5 Collectibles + score

**2026-11-03 note (M3.5):** pickups are no longer chunk placements (the 45 authored rows left
chunks.json; 970 placements remain). `game/collectibles.*`: `LaneOccupancy::of(slot)` samples the
slot's box colliders against a player-wide band per lane and metre (height-filtered against the
floor there, so the stairs barrier on the upper floor counts and ceiling tiles do not);
`CollectibleField` owns a 128-entry pool. `fill(slots)` lays rows into every slot beyond a zStart
frontier: three 4 m segments per chunk, 60 % chance each, one lane drawn from the lanes clear over
the row, one weighted kind (40/6/3/1), three items 1 m apart at floor + 1 m with a 0.7 rad phase
step; one `std::mt19937` of its own seeded from the run seed, so chunk picks and replays are
untouched and the draw count never depends on the chunk. `collect(playerBox)` runs in the
sub-step loop (rest-position sphere, r 0.3 m), `tick` retires items kRecycleMargin behind the
player and ages up to eight pops (0.15 s, scale 1 -> 1.6, oldest overwritten), `transformOf` spins
at 3 rad/s and hovers 5 cm at 4 rad/s off a 2π-wrapped clock. The HUD gained a digits-only score
row (`Hud::layout(row, withUnit)`, `drawScore`); `digitsOf` takes an int and clamps to an int
nine-nines constant (the float version rounded to 10^9 and would have printed nine zeros). Tests:
`test_collectibles` (occupancy on the real chunks, rows, determinism, weights, collect, tick, pop
overflow, a 24 km walk without allocation), test_hud and test_game extended.

### M3.6 Obstacle semantics

**2026-11-05 note (M3.6):** done by a different route than the lines above. Obstacles left the
chunks: a chunk is scenery only and must leave every lane clear, enforced three times
(`ChunkLibrary::resolveAssets` for `kit` chunks, `test_chunk`, `json2chunk.py --check`); the 21
obstacle placements were removed from `chunks.json`. `game/lanes.hpp`: `LaneOccupancy`, a slot as
3 lanes x 12 one-metre cells of `CellKind` (`Free < Jump < Dodge`); grid coordinates are the
source of truth for placed things and world coordinates are derived (`zOfCell`). `of()` survives
as the validator only. `game/obstacles.hpp`: `ObstacleField`, a pool of 64 `Obstacle`s laid by
`fill()` in patterns (`kPatterns`: single jump, single dodge, low bar, dodge pair, jump then
dodge) relative to an anchor lane that stays open, mirrored when a piece would leave the track;
nothing in the first 30 m, patterns at least `max(6, ceil(speed * 1 s))` cells apart across slot
boundaries, nothing on a ramp or the cell either side, slots filled nearest first so ring order
does not matter. The kinds are data: `kit.json` `lanes`/`context` -> `obstacle <asset> <1|2>
<any|indoor|outdoor>` lines in `kit.txt` -> `KitObstacle` -> `ObstacleSpec`, classed Jump when the
box top is at most `PlayerTuning::maxJumpTop()`; adding an obstacle is a kit edit, no code.
`jumpHeight` 1 -> 1.25 m with `jumpClearance` 0.2, so the 1 m pieces clear with 0.25 m to spare and
the stacks (1.4 m, 1.65 m) are the dodge kinds. `Difficulty`: `easyShare*` replaced by
`obstacleDensityStart/End` 0.12 -> 0.30 (`densityAt`), the chance that a candidate cell starts a
pattern; `minProgress` unlocks the harder patterns. `Generator`: the `start` tag rule and the easy
share are gone; `GeneratorRules::flatStart` (3) makes the first picks flat chunks (`exitY == 0`) so
a run begins on floor 0, and the feature rule stays. `CollectibleField::fill(slots, obstacles)`
reads `ObstacleField::occupancyOf` and lays its rows on cells (anchors 0/4/8). `Game`: obstacles
filled before pickups, `hit()` beside `findHit` in the sub-step loop, drawn from the pool, F1
outlines each live obstacle's cached box. Known data gap: every dodge kind is `indoor`, so outdoor
chunks get jump pieces only until the kit gains an outdoor dodge asset. Not done from the lines
above: the `easy` tag (moot), the stairs_down barrier (removed with the other placements).
Tests: `test_lanes.cpp`, `test_obstacles.cpp` (new), `test_game.cpp` (passive run dies on the first
lane-0 obstacle, timed jump, sidestep, ghost mode, clamped-dt sub-stepping), `test_collectibles`,
`test_generator`, `test_difficulty`, `test_kit`, `test_chunk`, `test_player` updated.

**2026-11-06 note (lane constants):** first item of the post-M3.6 cleanup review. The lane
geometry was written as literals in four files while `PlayerTuning::laneWidth` was a tunable
nothing else honoured. `game/lanes.hpp` is now a header with no includes holding `kMinLane`,
`kMaxLane`, `kLaneCount`, `kLaneWidth`, `laneX()`, `isLane()` and `laneIndex()`; the grid moved
to `game/lane_occupancy.hpp/.cpp`; `Player::kMinLane/kMaxLane` and `PlayerTuning::laneWidth` are
gone. Player, obstacles, collectibles and the grid all read the same constants.

**2026-11-06 note (collision files dissolved):** second item of the cleanup review. Since M3.6
the chunks are scenery, so `findHit` over the two nearby chunks never fired; it is removed with
`Hit`. What `game/collision.*` held is now with its owner: `Aabb` (with `overlaps` and
`overlapsSphere`, which replaces the `Sphere` struct and the free `intersects`) in
`game/aabb.hpp/.cpp` with no game includes, the player box as `Player::box()` with
`Player::kSkin`, and the placement box inside the validator in `lane_occupancy.cpp`. The hit
tests are `ObstacleField::hit` and `CollectibleField::collect`. With the chunk hit test gone the
validator is the only reader of a scenery collider, so it was widened to the whole track: the
three lane bands are a full lane wide (x from -3 to 3, no gap between lanes) and any height
above the floor counts. A `box` collider on a chunk asset now means "solid, keep it off the
track"; anything over the lanes (M3.7 ceiling, lanterns) must be `none` in the kit. The nearest
collider in the nine kit chunks is a sign at x = 3.03. Tests follow: `test_aabb.cpp`
replaces `test_collision.cpp`, the box case moved to `test_player`, `chunkAt` to `test_track`,
and the placement box (pivot scale, quarter turns, enclosing box at 45 degrees) is covered
through `LaneOccupancy::of` in `test_lanes`.

**2026-11-06 note (anonymous namespaces):** file-local helpers now sit in an anonymous namespace
nested inside the file's own namespace (`namespace game { namespace { ... } }`), in every
`.cpp` under `app/`, `engine/` and `game/`, so they no longer qualify their own layer's names.
`main.cpp` and the platform backends keep theirs at file scope: their types are global.

**2026-11-07 note (more cleanup items):** `ChunkLibrary` moved from `generator.hpp` to
`chunk.hpp/.cpp`, next to the prefabs it owns; `generator.*` is the Generator and its rules
only. `kPi` and `kTau` live in `engine/math/constants.hpp` (three private `kTau` copies gone).
`Skeleton` is `CharacterSkeleton`, matching `CatSkeleton`.
`LaneOccupancy::of` takes a `ChunkPrefab` and works in chunk-local space, so the validator no
longer builds a fake slot and `chunk.cpp` and `lane_occupancy.hpp` no longer include `track.hpp`.

**2026-11-07 note (one asset handle, data out of the parsers):** a `KitAsset` now carries its
`index`, an `AssetId` (its position in the kit, which is also its mesh in the `MeshRegistry`).
`Placement::meshId`, `ObstacleSpec::mesh`, `MeshRegistry::find` and the registry's name list are
gone, and with them two "unknown mesh" errors that could never fire. `resolveAssets` and
`ObstacleField::create` take the kit only, so `chunk.hpp` and `obstacles.hpp` no longer reach GL
and `test_obstacles` and `test_collectibles` run without the fake GL table. In the engine,
`Vertex` and `MeshData` live in `mesh_data.hpp/.cpp` and `Image` in `image.hpp/.cpp`; `obj.hpp`
and `bmp.hpp` are included only by the three files that read a file (`mesh_registry.cpp`,
`hud.cpp`, `renderer.cpp`).

**2026-11-07 note (each subsystem resolves its own assets):** `CharacterRig`, `CompanionRig` and
`CollectibleField` have a `create(kit)` like `ObstacleField`, each with its own table of asset
names and its own mesh ids; the shared lookup is `Kit::resolve`. `Game::create` lost its three
loops and `Game` its two id arrays: one line per subsystem, eleven constructor arguments instead
of thirteen. The constructors are private, so the tests build rigs from a five-line kit text.

**2026-11-07 note (tuning, braces):** `GameTuning { PlayerTuning player; Difficulty difficulty;
GeneratorRules generator; }` is the third argument of `Game::create`; each part goes to its
owner and the bundle is not kept. The defaults are the shipped game, so `main.cpp` is unchanged,
and `test_game` can now ask for a run with no obstacles, with an obstacle at every candidate, at
a fixed speed, with another jump or with a long flat start. Constructor member initializers use
braces everywhere, except a `vector` built from an iterator pair (`Generator::pool_`), where
braces would read as a list of two elements.

**2026-11-07 note (one parser convention):** every parser prints its compiler-style line
through `engine::parseError` or `engine::readFileError` and returns empty on failure: `optional`
for OBJ, BMP and chunks, `bool` for `Kit::load` and `ChunkLibrary::loadDirectory`.
`ChunkParseResult` is gone; the line parsers all return a `std::string` reason, empty on
success. `test_chunk` captures stderr and checks for exactly one line, no trailing period.

**2026-11-07 note (platform namespace):** `Platform`, `Key`, `InputState`, `Dimension`,
`WindowDesc`, `MouseState` and `createPlatform` live in `namespace platform`, next to
`platform::fs`. The backends nest their anonymous namespace inside it like every other file; in
the Cocoa backend the `@interface`/`@implementation` blocks stay at global scope and name the
class as `platform::PlatformCocoa`.

**2026-11-07 note (wrapTau):** `math::wrapTau(angle)` folds an angle into [0, kTau), guarding
the float case where a hair below zero rounds up to a full turn; it replaces the fmod-and-fix
idiom in both rigs and the collectible clock. `test_math` covers it.

**2026-11-07 note (HUD meshes):** `Hud` keeps its digit glyphs in a `std::vector<engine::Mesh>`
filled in the loading loop, so the `std::apply` that built an `std::array<Mesh, 10>` from a
`MeshData` array is gone; `kDigitCount` names the ten.
Glyph counts are `std::size_t` end to end (`kMaxDigits`, `digitsOf`, `layout`, the loops), so
the file went from twelve `int`/`size_t` casts to one, where a digit value indexes the mesh
table; the remaining casts are float conversions.

**2026-11-07 note (Track test-only API):** `Track::reset()`, `update(float)`, `frontZ`, `backZ`
and `covers` had no caller in the game and are gone. `test_track` drives the ring with a
Generator over one flat prefab and reads the edges off `chunks()`; `test_game` asks `chunkAt`.

**2026-11-07 note (cube fixtures out of assets/):** the three `cube_*.chunk` files the game
loaded and never picked live in `tests/fixtures/chunks/`. `tools/json2chunk.py` writes and
checks both directories; `run_add_test` hands every test the absolute path as
`RUN_FIXTURE_DIR`, read through `tests/support/fixtures.hpp`. `assets/chunks/` holds the nine
kit chunks only (832 placements then; 829 since M3.7d took three lanterns out of the view on
2026-11-09). A build directory from before keeps stale copies of the
three files next to its binaries until `run_assets` is re-run after deleting them.

**2026-11-07 note (asset generators):** `kitgen.py` reproduces the checked-in `kit.json`
byte for byte again: an obstacle's `lanes` and `context` are arguments of its `register(...)`
call, so running it no longer strips the spawn data. `chunks.py` is retired: the layouts in
`assets/chunks.json` were tuned by hand after it last ran (railings, pillars, the stairs ramp,
no authored obstacles or pickups), so the JSON is the source and `json2chunk.py` its converter.
The README commands say so.

**2026-11-07 note (backend.cmake, test helpers):** `cmake/backend.cmake` lists the four
backends that exist and nothing else: the "not written yet, use the stub" fallback, the
`EXISTS` guards and the Wayland branch are gone (the `linux-wayland` preset with them; M5.6
brings both back with the file). `CaptureStderr` and `TempDir`, pasted into ten and five test
files, live in `tests/support/capture_stderr.hpp` and `tests/support/temp_dir.hpp`.

### M3.7 Scene dressing

**2026-11-07 note (M3.7):** the ceilings, strip lights, ring lights and lanterns were already in
the M3.2 chunks, so this step is the emissive path only. The mask is a second texture in the
palette's layout, `assets/images/emissive_light_mask.bmp` (from `emissive_light_mask.png`, written
by `kitgen.py` from its `EMISSIVE` set, white at `white` and `screen_glow`, black elsewhere), bound
on unit 1 as `uEmissiveLightMask`; `mesh.frag` samples it at the same uv and mixes the lit color
toward the base color, so one shader serves everything and the HUD glyphs (white swatch) are no
longer shaded (closes the M2.8 note). The alternative, a bitmask uniform of swatch indices, would
have put the 8x6 grid in the shader and swatch positions in C++. `mesh.frag` refactored:
`toonRamp` and `lighting` functions, named constants matching `lighting.hpp` plus `kAmbient`
(0.38; the old 0.62 was `1 - kAmbient`). Tests: `test_lighting` (constants by declaration, the
mask uniform and the mix), `test_renderer` (two textures, mask-only failure releases the program
and the palette, both samplers and units set per frame), `test_bmp` (the mask on disk). Found on
the way: numpy versions disagree on `-0.0000` in `vn` lines; kitgen now adds `0.0` before
formatting, a one-time sign-only rewrite of 44 OBJ files.

### M3.7b Room brightness

**2026-11-07 note (M3.7b):** nothing in the chunk data: `Generator::nextChunk` returns a
`ChunkPick` (prefab + `lightLevel`), drawn from the same seeded stream on every pick so a seed
still replays the run; `PlacedChunk::lightLevel` travels with the prefab. The gradient is
per vertex, not per draw (a per-object value would step every 2 m floor tile): `Game::render`
hands `Renderer::setBrightnessZones` one `(zStart, zEnd, value)` per slot, `endFrame` uploads
them as `uBrightnessZones[16]` + `uBrightnessZoneCount` and sets the count to 0 for the
wireframe and HUD passes; `mesh.vert` sums soft-box weights per zone (`1 - smoothstep` over
`kBrightnessBlend` 4 m at each edge, adjacent zones share an edge so the weights sum to 1) and
adds the uncovered remainder as full brightness, `mesh.frag` scales the lit color before the
emissive mix. New `ShaderProgram::setVec3Array`. Tests: `test_generator` (levels, outdoor and
flat-start rules, replay, one draw per pick), `test_track` (level copied on reset and recycle),
`test_shader` (the array setter), `test_renderer` (packing, count order around the passes,
persistence, the sixteen cap), `test_lighting` (shader declarations mirror the constants),
`test_game` (zones match the ring every frame, restart, zero allocations). Point lights from
the lamps are deferred to M4 (after fog): sixty lights in view need a UBO and per-draw light
sets, a real engine step.

### M3.7c Point lights

**2026-11-08 note (M3.7c, replaces the M4 deferral in the M3.7b note):** uniform arrays, not a
UBO: 64 lights as `vec4` position + radius and `vec3` color are 448 components, under the 1024
GL 4.1 guarantees a fragment shader, and it is the brightness-zone pattern again (two array
uploads and a count per frame, zero per draw, count 0 for the wireframe and HUD passes). The
kit carries the lights (`KitAsset::light`, a `light` line that follows its asset line like
`attach`; `kitgen.py` `register(light=...)`, `json2kit.py` emits and checks it); `Game::render`
transforms each lit placement's offset through the placement's own model matrix and, past the
cap, keeps the nearest by `|z - player z|` with `std::nth_element`. The point term is not toon
ramped: soft pools under a cel-shaded sun; room brightness scales the sun only, so lamps are
what stays bright in a dark room. Attenuation `(1 - d / r)^2` reaches 0 at the reach, so nothing
pops at the edge. New `ShaderProgram::setVec4Array`, `Uniform4fv` in the loader. The lamp
colors in `kitgen.py` carry a 1.4 factor over the first draft, because the squared falloff is
0.52 under a strip light where the linear one was 0.72.

### M3.7d Tuning file

**2026-11-09 note (M3.7d):** a text file over ImGui: no new third-party code, works on all
three CI targets without a window, and the tuning sessions are diffs of one file. Grammar
`<section>.<key> <value>`, comments on their own lines; `parseTuning` reuses `engine::nextLine`
and prints `<file>:<line>: <message>` like the chunk and kit parsers. `engine::FileWatch` polls
`last_write_time` once per frame (the constructor stats the file, so the first `changed()` is
false). `Game::applyTuning` forwards to `Player::setTuning`, `Generator::setTuning`,
`ObstacleField::setTuning` and `setMaxJumpTop`: player, curve and spawn rhythm apply from the
next frame, the generator rules and the opening from the next restart, so a run in progress is
never rebuilt under the player. The spawn rhythm (`openingMeters`, `minGapSeconds`,
`minGapCells`) moved from `ObstacleField` constants to `SpawnTuning`. One naming rule, the file's
section plus `Tuning`: `Difficulty` became `DifficultyTuning`, `GeneratorRules` became
`GeneratorTuning`, and every holder has a `setTuning`. `ShaderProgram` polls its two files through
`FileWatch` as well. `tools/trackdump` (2026-11-09) replays the spawner without the game and prints
the lane grid per metre with stats, so a tuning is read off a text file before it is felt; the
first dump showed why density alone does nothing: the gap `max(6, ceil(speed * 1))` caps the
field at one pattern per 9 to 17 m, and 80 of 100 pattern weight is a single piece in one lane.
The pattern table's weights and unlocks are live too: `PatternSpec::name` is the key,
`SpawnTuning::patterns` (a `PatternTuning` per entry, defaulted from the table) is what
`rollPattern` draws with, `patterns.<name>.weight 0` disables an entry and an all-zero table
spawns nothing; the roll still takes one RNG draw, so a seed replays the same field.
Lanterns: hang shortened
to 0.72 m in `kit_concept.py` and the centre-column lanterns dropped from `thai_area`, because
the line of sight from eye y 2.5 to y 1.1 eight metres ahead clipped the old 1.1 m tassels.

### M3.7e Patterns as rows

**2026-11-09 note (M3.7e):** the anchor-lane stamps could never force a player who already sat
in the open lane to react, and every new pattern was a rebuild. Now `game/pattern.hpp` holds
`Pattern` (fixed `kMaxPatternRows` = 8 rows of three `CellKind`, weight, unlock) and
`PatternSet` (`kMaxPatterns` = 16), both trivially copyable inside `SpawnTuning`, so `fill`
and `applyTuning` still allocate nothing; names live only in the parser's duplicate check.
`ObstacleField::fits` wants every J or D cell on a Free plan cell with the last row inside the
slot, `stamp` places the cells row by row with a spec per cell for the slot's context, and the
parser enforces "one lane Free or Jump through every row", which with the gap rule keeps a run
solvable by construction. A Jump in the path lane is the only forcing cell: `DJD` is the
hurdle wall. The two-lane low bar and the `lanes` column of kit.txt, kit.json, `kitgen.py`
`register()` and `json2kit.py` are gone; `low_bar` stays scenery. `Game::create(assetRoot,
seed)` loads `assetRoot/tuning.txt` like `kit.txt`, the three-argument overload takes a loaded
tuning, `main.cpp` watches whichever file it loaded, so a save of the asset file reloads in a
Debug build without any flag. The shipped scalars are back at the struct defaults; the
2026-11-09 experiment (density 0.35 to 0.8, gap 0.4 s and 1 cell, ramp 300 m) is a one-save
change away and `trackdump` reads it off before it is felt.

### M3.7f The pattern owns its gap and its difficulty

**2026-11-09 note (M3.7f):** the global gap fought the patterns (one rhythm for a single jump
and a corridor) and unlocks were cliffs. Seconds for the gap because the reaction distance
doubles over the ramp; `ObstacleField::gapCellsAfter(pattern, speed)` = ceil(speed * gap).
`rollPattern` scales each weight by max(0, 1 - |difficulty - progress| / window) and falls back
to the base weights when nothing is inside the window, so a coverage hole in the set never
empties the field; one `rng_()` draw as before, mapped to [0, sum) as a float. A `gap 0` is
legal and the author's risk. Removed: `spawn.minGapSeconds`,
`spawn.minGapCells`, `ObstacleField::gapCells`, `Pattern::unlock`.

**2026-11-09 note (trackdump removed):** the spawner replay tool under `tools/trackdump`
(added with M3.7d, mentioned in the notes above) did its job for the pattern redesign and was
removed the same day to keep the repo to the game, its tests and the Python asset pipeline.

### M3.8 Art pass

**2026-11-10 note (M3.8, the tool):** the walk is an inspect mode inside the game, not a
separate viewer: F1 pauses the run (no movement, spawning, collision or run time) and orbits the
slot under the player with `engine::OrbitCamera` through `game::Inspector`, which also owns the
collider overlay and its unit cube (so it needs a GL context, like the rest of the scene).
Enter steps the ring, Space toggles the wireframes, the arrows and a left-button drag orbit, the
wheel zooms by `kZoomPerNotch` per notch; F1 again resumes on that frame. The fog is lifted
while inspecting so far slots show. `game::Input` split into `PlayInput`, `InspectInput` and
the F1 toggle; main.cpp's `mapInput` fills both halves every frame and the game reads the one
its mode wants, so Space and Enter serve both. The collider overlay no longer exists during a
live run; it comes back as a flag if ever needed. The walk itself and the asset fixes are the
rest of the step.

**2026-11-02 note (camera framing, fixed with M3.4):** at 3 m back the 50° frame's bottom edge
met the ground 0.6 m up at the player (feet cut off) and 0.8 m up at the cat (hidden), and lane
-2 sat ~38° off-axis with half the torso outside a 16:9 window. `kCameraBack` 3 -> 4.5 m: the
bottom edge now reaches the floor 0.25 m behind the feet and just under the cat, lane ±2 is 27°
off-axis, and the camera still sees a 1 m barrier 10 m ahead over the player's head (5° to
spare; 5 m would leave 3.5°). No sway: the camera stays on x = 0.

### M3.11 Vivid pass

**2026-11-12 note (M3.9-M3.11, assets only):** done in the tooling; no game code changed.
Heights snapped: `box` 0.6 -> 0.5 m (hop), `crate` 1.0 m deep -> 0.6 m, `turnstile` 1.02 -> 1.0 m
and 1.0 -> 0.6 m deep (now `any`), `box_stack` 1.405 -> 1.8 m, `chair_stack` 1.65 -> 1.8 m;
`fallen_monitor` (0.3 m) is scenery. New in `tools/kit_campus.py`: obstacles `cone_bar`, `poufs`,
`barricade`, `kiosk` (lit screen), `banner_stand`, `menu_board`, and 28 scenery pieces
(skybridge truss, roof, deck and parapet, rail track, grass, three stall fronts, garden rail,
white column, post box, asphalt, carport, two cars, scooter, brick block, gloss floor,
shutter, EXIT sign, stripe and cluster floors, accent wall, lounge bench, plant shelf, and
`speed_gate`, the turnstile mesh as scenery because a chunk may not place an obstacle). The
kit is 80 assets and 7308 triangles, 12 obstacles: hops `box`/`cone_bar`/`poufs`, hurdles
`barrier`/`barricade`/`crate`/`turnstile`, dodges `banner_stand`/`box_stack`/`chair_stack`/`kiosk`/
`menu_board`. `food_arcade` is not tagged outdoor: it has a roof, and outdoor means open sky
(daylight 1.0), so it draws indoor obstacles. The vivid pass is data: ceilings are light
(`ceiling_tile` underside cream), desks white, plain walls are `wall_accent`, teal floor
stripes every 6 m, the cluster floor in desk_area. 12 chunks, 1182 placements.
Still yours: a class on `ObstacleSpec` and `j`/`J`/`D` pattern rows (hop and hurdle are both
`J` until then).

**2026-11-12 note (official 42 logo):** `docs/kit/42_logo.svg` is traced into eight convex
pieces (`LOGO_42`, `logo_42()` in `tools/kit_concept.py`) and extruded onto `pillar_42`, the
hoodie, the `sign` and the `banner_stand`, replacing the box-built 42. `tools/digits.py` redraws
the HUD digits and capitals in the logo's style: a 3 x 5 grid of 0.2 cells, each full, empty or
a 45-degree half (the font's 4 is the logo's shape), so strokes are 0.2 thick instead of
0.14. Same 0.6 x 1 cell and origin, so the HUD layout is unchanged. Kit: 7340 triangles.

**2026-11-12 note (review of the campus update):** four follow-ups, tooling and tests only.
- The HUD font had near-twins on its 3 x 5 grid: an 8 differed from a 0 by one cell, and
  1782 read as 1702 on the menu. `tools/digits.py` gains two cells, `>` and `<`, a full
  cell with a notch cut into one side. The 8 is pinched at the waist, the B notched on the
  right, and the Q has a tail in its counter. Every pair of digits is now about 1.5 cells
  apart, which `test_hud` holds. A 0 and an O are still the same glyph; no line of text shows both.
- The `collider` strings in `kit.json` were typed by hand and seven had drifted from their
  mesh, `menu_board` by 28 cm. `register()` in `kitgen.py` now writes the box size from the
  measured bounds. The game always read the bounds, so nothing changes in play.
- The kiosk's light is data nothing reads: M3.13 below.
- The rule that a pattern cell is dropped when its context has no kind of that class lost
  its only test when `menu_board` became the outdoor dodge. `test_obstacles` has it back, on
  the real kit minus that one obstacle line.

### M3.12 Obstacle classes in code

**2026-11-12 note (M3.12):** built as specified. `CellKind` is `Free, Hop, Hurdle, Dodge`,
weakest first, with `isJumpable()` for the two a jump clears. `ObstacleField::kindFor` tests
for Dodge first, so a jump tuned below the hop height turns a 0.5 m piece into a Dodge and
not into a hop nobody can clear; a higher jump makes hurdles, never hops. The decision left
open in the entry went the small way: `create` still asks only for something jumpable and
something to dodge, and a pattern cell whose class has no kind is dropped, as a cell whose
context has none already was.

**2026-11-12 note (a fuller pattern set):** at the user's request, with the classes in.
`assets/tuning.txt` goes from 6 patterns to 15 and the density from 0.12..0.3 to 0.22..0.5
(also the defaults in `difficulty.hpp`). Three rules, written above the lines in the file
and held by `test_obstacles`: one decision solves a pattern (a lane with no Dodge and at
most one jump, because rows are metres and time halves at 16 m/s); the gap is 0.5 s after a
pattern with no jump and at least the 0.6 s jump after one with a jump; no hurdle and no row
mixing a Dodge with a jump is at home below 0.4, so the run opens on hops. New shapes:
`hop_row` and `hurdle_row` (jump in any lane), `side_block` (two lanes shut), `split_row`
(`jDj`), `forced_hop` (`DDj`). By the arithmetic a pattern comes about every 1.2 s at the
start, where it was 1.7 s, and every 0.9 s at full speed; the densest ring holds 33 of the
pool's 64 pieces. Not yet played: the weights and gaps are a first guess for M3.8 to tune.

### M3.13 Lights from live obstacles

**2026-11-12 note (M3.13):** one helper in `game.cpp`, `gatherLight(asset, model, lights,
count)`, used by the chunk placement loop and by `submitObstacles`, so a light is gathered
the same way whoever placed the asset. The obstacle pass moved above the nearest-64 cut and
`setPointLights`; draw order is the renderer's, so nothing else changed. `test_game` runs a
ghost run of dodges until a kiosk stands ahead: its light is uploaded at the position plus
the model-space offset, a kiosk retired to the pool goes dark, and the lights follow their
pieces across an origin rebase. Not yet seen in a run.

## M4 — Rendering polish and bonuses

**2026-11-12 note (docs folder):** the screenshots under `docs/progress/` and the Blender
renders under `docs/kit/` left the tree, at the user's request: 19 MB of images that every
asset change rewrote. `docs/` keeps the concept image only. The dated notes above and below
still name those files; they are in git history, last at `217caf8`. `tools/blender_render.py`
and `tools/preview.py` now write to `build/renders/`, which git ignores.

### M4.1 Distance fog

**2026-11-09 note (M4.1):** radial distance from the eye instead of view-space depth: the
fragment shader already had `vWorldPos` for the lamps, so one `uCameraPosition` uniform does
it and no view matrix is uploaded; the camera never turns, so the two look the same here. The
fog color is the clear color (`uFogColor` is uploaded from `clearColor_`), so the 80 m clip and
the 84 to 96 m spawn front both vanish into the background and the game-over tint fogs red for
free. `Renderer::setFog(start, end)`, `Game::kFogStart` 35 m and `kFogEnd` 75 m under
`kFarPlane`; the mix is the last operation in mesh.frag so emissive swatches fade too; the
wireframe and HUD passes upload `kNoFog` (1e9) for both distances next to the zone and light
count resets, else the HUD, drawn near the world origin, would fog out after 35 m of running.
The divisor is guarded with `max(..., 1e-6)` for those passes.

### M4.2 Fixed timestep

**2026-11-10 note (M4.2):** the accumulator is `engine::FixedStep` next to `FrameTimer`, fed
the clamped frame delta, so a stalled window runs at most six steps and `Game::update` keeps
its plain `deltaTime` (every older test still drives it at 1/60). Two things the plan line
did not name. Input: `pressed` flags are per poll, so a 144 fps frame with no step would drop
a jump and a 30 fps frame would apply it four times; main keeps a pending `game::Input`
through `mergeInput` (edges or-ed, orbit deltas added, zoom multiplied) and clears it after
the first step. Blend: only the player's feet and the chase camera's eye and target are
interpolated (`Game::camera(alpha)`, `render(renderer, alpha)`, both defaulting to 1); the
cat is placed from the feet, the world is static, and rig poses and HUD text stay at step
granularity (8 ms). `update` copies feet and camera before anything moves; `startRun` now
sets the chase camera itself and resets the copy, so a restart is a cut, not a one-frame
sweep from the game-over spot, and a fresh game no longer shows the default camera until its
first update. The orbit camera is never blended. `tests/test_input.cpp` replays main's loop
over a `Player`: x and y are bit-identical at 30, 60 and 144 fps.

### M4.5 Origin rebasing

**2026-11-11 note (M4.5):** the shift is `Game::kRebaseDistance`, 40 chunks = 480 m, not
500: every `zStart` stays on the 12 m grid of a fresh run and every sum stays exact, which
the float `==` on `Obstacle::slotZEnd` needs. `Game::rebaseIfFar` runs in the Running branch
after the two `tick` calls and before `camera_ = chaseCamera()`, so the inspector and game
over never see one; it calls `rebaseOrigin(dz)` on the player, the track and both spawners
and shifts the blend copy (`previousFeet_`, eye and target of `previousCamera_`).
`distance()` is `rebasedMeters_ - player z`, zeroed in `startRun`. Considered and dropped:
storing obstacles and coins as integers (chunk serial, cell, lane) so that only the player
and the ring hold a float z; about ten times the code, a stale-serial window at recycle,
and pops and the blend copy would still need the shift. The risk it answered, a stored z
nobody shifts, is covered by tests instead: twin fields (rebased against unmoved) for track,
obstacles and coins over 2 km and more, and a 1.6 km ghost run in test_game that fails on
anything outside the ring's span, on a slot filled twice, on a step in distance, speed or
score, and on a blend swept across the shift. Not pinned by a test: the z of a pop in
flight (private, 0.15 s). The "no jitter after 30 minutes" check is by construction, the
player never being more than 480 m from zero; nobody sat through a 30 minute run.

### M4.6 Post-process

**2026-11-12 note (M4.6):** done out of the planned order, at the user's request, before the
slide, instancing and shadows.
- `engine::RenderTarget`: a framebuffer over an RGBA8 color texture and a 24-bit depth
  texture, both clamped at the edge, depth sampled nearest. A depth texture and not a
  renderbuffer, so the outline can read it later with no engine change. Five new GL entry
  points, 54 in the table.
- The frame is two parts. `beginFrame` makes the target, or remakes it at a new size, binds
  and clears it. `endFrame` draws the sky and the lit list into it, then onto the window:
  one triangle through `post.vert` / `post.frag`, then the wireframes and the HUD, which
  the pass does not touch. The scene texture sits on unit 2; units 0 and 1 stay the palette
  and the mask for the HUD.
- `PostSettings` (vignette, saturation, contrast, tint) with neutral defaults, set through
  `Renderer::setPost`. `post.frag` gives each uniform the same default as its initialiser.
  `Game::kPost` is the game's look, 0.6 / 1.35 / 1.15; the inspect mode resets to neutral, so
  the art pass sees the true palette.
- Behavior change: a 0 x 0 framebuffer (a minimised window) used to draw a frame at aspect
  1. There is no target of that size, so that frame now draws nothing and prints nothing.
- Checked on the driver (OpenGL 4.1 Metal) with a scratch program: the target is complete,
  the defaults reproduce the input exactly, and each effect matches the CPU within 0.002.
- The first numbers, 0.35 / 1.15 / 1.05, were measurably there and invisible to the eye. A
  rebuild per try is the wrong loop for a look: `post.*` keys in `tuning.txt` are the next
  small step if the look is to be tuned by play.
- Not done: the outline. It is M4.6c below.

### M4.6b Screens through the post pass

**2026-11-12 note (M4.6b, why):** the daylight dim only reached what daylight lights. Point
lights, emissive screens and glass kept their full strength behind the text, and the sky
needed its own tint to follow. The post pass sees the finished picture, so one multiply
covers all of it, and the HUD is drawn after the pass, so the text stays white.

**2026-11-12 note (M4.6b, done):** `Game::postOf(state)` picks between `kPost`,
`kScreenPost` (tint 0.45, saturation 0.3, vignette 0.8) and `kGameOverPost` (saturation 0,
tint 0.6 / 0.15 / 0.15). Seen on the menu by day: the text reads. Pause, game over and a
screen at night are covered by tests of what they upload, not by a look at the window.

### M4.6c Outline

**2026-11-13 note (M4.6c, done):**
- `post.frag` reads five depths with `texelFetch`, turns each into metres with the frame's
  clip planes, and takes the second difference over the centre's distance. A flat face gives
  about 0.00001 there and a silhouette 0.05 and more; the line comes in between 0.02 and
  0.06. It is mixed in before the grade, so a screen's tint darkens the lines too.
- `PostSettings` gained `outline`, `outlineStart` and `outlineEnd` (0, 20 m, 45 m). The
  renderer binds the depth texture on unit 3 and uploads the camera's planes each frame. No
  new GL entry point. The game draws at 0.5 in every state and at 0 while inspecting.
- Checked on the driver (OpenGL 4.1 Metal) with a scratch program and a known depth picture:
  strength 0 changes no pixel, the lines match the CPU within 0.0024, a box at 55 m and the
  open floor get none. Seen in a scratch build of the menu at strength 1: lines on benches,
  trees, pillars, coins and the runner, none on the floor or at the far end.
- Not seen: a run at 16 m/s, and the runner's limbs in motion, where lines inside the
  figure may flicker with the threshold. Both go on the art pass list.

### M4.7 Menu / pause / game-over

**2026-11-11 note (M4.7):** `GameState` is `Menu, Running, Paused, GameOver`; the game starts
on the menu with the first run already loaded behind it, so confirm only flips the state and
`--seed N` still plays seed N. One rule for Escape: one level up (inspect, then pause, then
menu, then quit through `Game::quitRequested()`; main no longer reads the key). The switch in
`update` handles one state per step and main's pending input is cleared after the first step,
so one press is one transition even on a six-step frame, and the Space that starts or resumes
is not also a jump. Input: `PlayInput` lost `restart` and gained `pause`; `MenuInput{confirm,
back}` is new; the R key is no longer mapped. The inspector stays a mode on top of the state,
not a fifth enum value: inspecting a game-over spot is a real combination and an enum value
would need a return-state variable anyway. Text: `tools/digits.py` also writes 26 capitals on
a 5 x 7 dot matrix into the digit cell (`assets/hud/letter_a..z.obj`), `Hud::drawText` centres
a line of capitals and digits, and `game/screens.{hpp,cpp}` holds the three screens and their
strings so game.cpp does not grow. Behind a screen the scene's brightness zones are scaled by
`Game::kScreenDim` (0.35): white text on the pale floor was unreadable, and emissive swatches
stay bright; the clear color also changes per state. Best distance: whole metres, raised in
`endRun` only (a run abandoned from pause is no record), kept in `Game` as a number; main
loads `best.txt` next to the executable through `app/best_distance` and saves when it grows.
`Game` itself never touches the disk. On macOS the file will sit inside the bundle after
M5.1 (`TODO(M5.1)` in main.cpp). The implementation was written by Claude on request
("finish this step for me") from the user's headers. Checked by eye: the menu only; pause and
game over are covered by tests of what they submit, not by a look at the window.

### M4.10 Daylight from openings

**2026-11-12 note (M4.10a, how it got here):** four designs were weighed. (1) The first
brief kept the M3.7b room level and raised it to the daylight where that was brighter: the
smallest change, kept every seed, but not a model. (2) One level for the whole picture from
the openings around the player: dropped, a bright hall ahead would look as dark as the
corridor the player stands in, so no light at the end of the tunnel; light belongs to the
place, not to the viewer. (3) Fixed-length cells along z with interpolation, a row of light
probes: postponed. Every chunk is 12 m (`ChunkPrefab::kLength`), the factor is a share and so
independent of length, the vertex shader already blends zone edges over 4 m, cells along z
give stripes across the corridor because a zone knows nothing about x, and M4.4 will put
sunlight where it lands; cheap to add later (4 m cells, 27 zones, the cap raised to 32).
(4) What was built: the user's three rules, evaluated per slot. Consequences taken with it:
the generator's per-slot light level is gone (`GeneratorTuning::lightLevels`, `ChunkPick`,
`PlacedChunk::lightLevel`, the `generator.lightLevels` key): dimming a closed room's lamps
would leave its obstacles in the dark, and variety now comes from the prefabs' own factors.
Its draw went with it, so a pick is one draw and every seed lays a different track than
before; nothing depended on old seeds but the tests. `nextChunk` returns the prefab pointer.
`wall_glass` and `wall_window` as point lights was dropped too: daylight through glass is
rule 2, and 12 lights a chunk would eat the 64-light cap. `straight` lost its `start` tag,
so every run opens with `entrance` three times, one behind the camera.
Looked at in play by the user and accepted at `light.floor` 0.15. A pool with no flat
`start` chunk falls back to the whole pool, stairs included; pinned in test_generator, not
rejected at load.

### M4.11 Sky

**2026-11-12 note (M4.11a with M4.10b):** built as one step, because the sky colors, the fog
color and the outside light level have to move together. One number drives all of them: the
time of day, 0 midnight to 1 with 0.5 noon. `game::skyAt(timeOfDay)` blends four keyframes
(night, dawn, day, dusk; constants in sky.cpp) linearly and returns the three sky colors and
the outside level in one `SkyState`; `Game::render` hands the colors to
`Renderer::setSky`, the renderer fogs toward `sky.horizon`, and the zones use
`light.outside * sky.outside`, so `light.outside` now means the level at noon. The clock
(`Game::timeOfDay`) advances only in the Running step, at `dt / sky.dayLength`, wraps at
midnight and restarts at `sky.startTime` with every run; a day length of 0 stops it. The
night keyframe keeps the outside level at 0.25, above `light.floor`, because the outdoor
chunks have no lamps. Deviations from the plan line: drawn first with the depth test off,
not at maximum depth, which needs no `DepthFunc` in the GL loader; fog toward the horizon
color, not toward the sky color in the fragment's direction, which keeps `objects.frag`
free of the gradient and is exact where far geometry sits, at the horizon; no sun disc yet;
the state tints are not a renderer uniform but a multiplier `Game` applies to the three
colors (grey on the menu and pause, red on game over, none while inspecting), and the four
clear-color constants and `Renderer::setClearColor` are gone, the clear color being the
horizon. The view ray is the screen corner unprojected on the far plane minus the same
corner on the near plane, through `uInverseViewProjection` (`math::inverse`, identity when
singular), left unnormalised so it interpolates linearly. `mesh.vert`/`mesh.frag` were
renamed `objects.vert`/`objects.frag` by the user. The two sky shaders were written by
Claude on request ("write shaders for me") and checked on the real driver with a scratch
program: compiled, no uncovered pixel, within 8-bit rounding of the same gradient on the CPU.
`fullScreenTriangle()` carries uv 0..2 so M4.6 can sample a texture with it.

### M4.12 Transparent glass

**2026-11-12 note (M4.12, the data side):** the assets are ready before the code.
- The mask's green channel is opacity: 255 on every swatch and on empty cells, 76 on `glass`
  (`OPACITY = {"glass": 0.3}` in `kitgen.py`). Red is unchanged, so nothing looks different
  until the shader reads green. Emissive swatches are now (255, 255, 0), not white.
- Mixed meshes take the index-range route, not the two-pass discard: `kitgen.py` writes the
  opaque faces first, then `usemtl glass`, then the blended faces. `wall_glass` is 216 + 36
  indices, `railing` and `turnstile` end in 36 and 72. The cost is one loader change after
  all: `parseObj` must record where the `usemtl glass` range starts. The gain is no `discard`,
  no second draw of the opaque part, and no flag to carry from `kit.txt` to the renderer.
- The file keeps the name `emissive_light_mask`; it now holds two facts.


**2026-11-12 note (M4.12, done):** as built.
- `parseObj` marks the faces after `usemtl glass` as `MeshData::blendedIndexCount`; another
  material after it is an error. `Mesh` exposes `opaqueIndexCount()` and `blendedIndexCount()`.
- `Renderer::endFrame` draws the lit list twice: `IndexRange::Opaque`, then
  `IndexRange::Blended` with `GL_BLEND` on, `SRC_ALPHA / ONE_MINUS_SRC_ALPHA` and depth writes
  off, from the byte offset of the tail. An item with an empty range is skipped before any
  bind or uniform. `FrameStats::blendedDraws` counts the second pass; the stats line prints it.
- `objects.frag`: alpha is `mix(opacity, 0.85, (1 - facing)^3)`. The ceiling can sit below 1
  because only glass faces are ever drawn with blending on; alpha on opaque faces is ignored.
- No sort, as planned. Seen on screen only at the menu: trees show through the entrance
  chunk's side panes. `open_space`, the railing and the turnstile at night are not yet looked at.

**2026-11-12 note (window walls):** the pane of `wall_window` was the emissive `screen_glow`,
left as "a separate decision" above. It is `glass` now, at the user's request, so six meshes
carry a blended tail: `wall_glass`, `wall_window`, `railing`, `turnstile`, `speed_gate`,
`bridge_roof`. One swatch changed in `kitgen.py`; no code did. Its `envelope` stays 0.4
open, so no daylight factor moved. Sixteen placements change look, in `desk_area`,
`straight`, `narrow_corridor` and `thai_area`. Behind those panes there is only sky, so a
window is bright by day and dark at night until M4.11b puts a skyline there. The menu
frame went from 48 to 52 blended draws, so the panes do reach the glass pass; not yet seen
in a run.

### M4.14 HUD image

**2026-11-13 note (interface as textures, decided against):** asked whether to redo the
interface as pictures drawn inside the post pass. No on both halves. The post pass filters
one picture; text that changes each frame would need a second target and a composite,
which is the HUD pass with one more step, and anything drawn inside the pass would be
graded and vignetted. Bitmaps are sharp at one size only. M4.14 is what remains of the
idea, and M4.13 fixes the one visible flaw of the meshes.

### M4.15 Runner v3 rig

**2026-11-13 note (M4.15b, the approach):** the legs are solved, not curve-fitted. Each
foot follows a path relative to the hips: while planted, a straight line on the floor moving
back at exactly the ground speed; in the swing, an arc. Two-bone inverse kinematics (the law
of cosines) turns the ankle's position into the thigh and knee angles. A thigh on a sine
slides the planted foot about 9 cm each way at a 35 degree swing, so the sines above cannot
meet the 5 cm check; with the path, the slip is zero by construction and the knee's fold in
the swing and its give in mid-stance fall out of the geometry. A scratch prototype with
stride 3.2 m, contact 0.5 m, foot lift 0.28 m and the hips riding 3 to 6 cm low gave: slip
0, knee 7 degrees at contact, 47 at mid-stance, 117 at mid-swing. The stride doubles from
1.6 m: at 8 m/s that is 5 steps a second, not 10, with a flight phase between contacts.
Left out: the pelvis yaw. `CharacterPose` has no field for it and the chest twist carries
the counter-rotation. Added: a stand-to-run weight, so the menu shows a standing runner.

**2026-11-13 note (M4.15b, as built):**
- `solveLeg(thigh, shin, forward, down)` is the two-bone solver, a free function so the
  tests call it directly. `legAt` and `runPose` in `character.cpp` hold the foot path and
  the body curves; `joints()` blends standing into the run by `runWeight()`, then toward the
  jump pose.
- The swing is a cubic that leaves the ground and meets it again at the ground's own speed,
  so the foot trails after it lifts and reaches past its landing point. An eased line from
  back to front was tried first: correct, but the feet never got far apart and it read as a
  trot.
- The phase is 0 as the left foot lands. `kStrideLength` is 3.2 m, `kContactLength` 0.5 m.
  `kLegSwing` is gone: the leg angles come out of the solver.
- The pelvis lean turns the legs with it, so the thigh joint is the solver's angle less the
  lean, and the foot gives back thigh and knee to keep a planted sole level.
- The arms and the chest turn against the legs on one cosine; the elbow closes as its arm
  comes forward. The head gives both leans back; the twist on a leaned spine leaves the
  gaze a tenth of a degree off level.
- Measured by the tests: a planted sole moves under 5 mm along the track through a contact,
  at 8 and 16 m/s, and stays within 2 mm of the floor. Knee 7 degrees at contact, 47 in
  mid-stance, over 100 in the swing. No foot goes through the floor anywhere in the cycle.
- One sharp moment remains: a knee leaving a fully straight leg bends about four degrees in
  a two-thousandth of a cycle. It is continuous, and the natural look of a leg unlocking.
- Seen: a strip of eight poses drawn from the real rig's matrices, from the side and from
  behind. Not seen: the game itself at speed, which is the first done-when and yours to judge.

**2026-11-13 note (M4.15c, as built):**
- `math::Spring` (`engine/math/spring.hpp`): a critically damped spring stepped with the
  exact solution of its equation, so 30, 60 and 144 steps a second give the same motion.
  `kick(peak, rate)` is a push that carries the value `peak` away before it comes back.
  `math::smoothstep` is the S-curve both pose blends now go through.
- The jump is three keys, the launch, the tuck and the reach, each given as where the hips
  and the feet are and solved with the leg solver. The vertical speed over the take-off
  speed picks between them: `lerp(tuck, launch or reach, rise * rise)`.
- One spring is the hips' dip: pushed 3 cm at take-off and 6 cm at landing. It lowers the
  hips under every pose, and the solver bends the knees to keep the feet where they are.
  That is both the anticipation and the landing squash. The game cannot hold the jump back
  for a crouch, so the take-off dip plays over the first frames in the air.
- Two springs are the lean: the chest toward the sideways speed, capped at 14 degrees, and
  the head following the chest at half the rate. `CharacterPose` gained `roll` and
  `headRoll`, nineteen fields now.
- `update` takes a `CharacterMotion`: distance, sideways speed, the rise, the state. The
  game fills it in `advanceRun`.
- Deviation: the tuck lifts the soles 16 and 24 cm over the feet point and no more. The
  reference pose lifts them 55 cm, which would promise a clearance the collision box, which
  stands on the feet point, does not have.
- Known: for three 120 Hz steps after landing a toe or a heel is up to 2 cm in the floor.
  The air pose and the run are mixed angle by angle there, and a leg between two bent poses
  is a little longer than either.
- Seen: a strip of twelve poses through a jump, drawn from the real rig. Not seen: the game.

**2026-11-13 note (M4.15e, as built):** written by Claude at the user's request ("implement
this step for me"), the same day it was asked for.
- The beats are at 0.07, 0.22, 0.42 and 1.0 s. The first is a blend from the joints at the
  hit, fast and then held; the others blend the keys' targets and solve the legs.
- The hips are not in the keys. They follow one arc: back at a steady speed to `kFallShift`
  0.72 m, down as the square of the time. So the recoil is no stop on their way.
- Deviation: the rebound is a closed form of the clock, `kSeatBounce * x * exp(1 - x)`, not
  a kick on `dip_`. A dip goes down, and the seat is already on the floor.
- Deviation: no `kSeatHeight`. The seated hip height follows the pelvis' tilt from two
  numbers of the mesh, `kSeatDepth` and `kSeatBack`, and a test ties both to the OBJ.
- Deviation: in the impact the legs are solved again from where the feet were, not mixed
  angle by angle. Mixed, a foot went 3 cm under the floor for 25 ms. Solved, a leg that was
  straight buckles with a square root's steep start, which the continuity test allows for.
- Deviation: the slump does not keep the hands on the floor. They touch it as the seat
  lands, then the arms drape outside the legs. So the "hands within 1 cm" check is gone:
  nothing above the seat touches anything, and the breath can move all of it.
- The breath is deeper than first proposed, so it shows from the chase camera: the chest
  turns 6 degrees each way while panting and 3.5 at rest, which moves the shoulders 4.5 cm.
  The arms give 0.8 of it back and shrug by half of it; the head gives half back, 0.6
  radians of the clock late. The clock adds up the rate of each step's middle, and only the
  part of a step after the seat counts, so 30 and 1000 steps a second agree.
- A crash in the air: `Player::fall` cuts the rise and brings the feet point down, and the
  rig's clock waits at the recoil until it is. `player_.update` would not do: its lane ease
  would carry the body sideways into what it hit.
- Seated, every vertex is behind the feet point by 5 cm. The fall reaches no further ahead
  than the run did at the hit.
- Seen: two strips of the real fall, from the side and from behind. Not seen: the game,
  where only the menu can be reached without playing.

**2026-11-14 note (M4.15e, the tests checked):** the code of the fall was broken on purpose 48
ways in a scratch copy, one at a time, to see which breakages the tests notice. 47 were
caught. One passed: on the game-over screen the rig was not told whether the player is in
the air, which is what holds the fall's clock at the recoil until a crash in mid-jump has
come down. `test_game` now checks that: eight frames after the touchdown the hips are still
coming down, six more and they rest. A second finding: with gravity removed from
`Player::update` three loops in `test_player` and four in `test_game` waited for a landing
that never came. They are bounded now, so a broken integrator fails in seconds instead of
hanging the job.

**2026-11-13 note (M4.15a, done):**
- `CharacterSkeleton` holds the ten sockets, and `fromKit` prints one line per missing one:
  `game: runner_thigh has no 'knee' attach line`.
- A pose is data: `SidePose` (six angles a side) inside `CharacterPose` (lift, pelvis, chest,
  twist, head, left, right), with a `lerp` over all seventeen floats.
- `pose(feet, joints)` walks the tree and knows nothing of running; `joints()` is the motion,
  and `pose(feet)` is the two together. The two-argument form is what the tests feed the
  reference poses through, and what M4.15d will call with the slide.
- The motion is still v2's: thighs and upper arms on one sine, the bob as `lift`, the jump
  pose all zero. One change of behavior: the bob now fades out in a jump with the rest.
- The four `char_*` meshes and their five sockets are gone from the kit: 85 meshes, 9,428
  triangles, 12 attach points. `blender_render.py` and `preview.py` place the v3 runner.
- Tests: the all-zero pose puts both soles on the floor exactly; every joint stays closed in
  the rest, run, jump and slide reference poses; each angle turns the way its comment says;
  each joint moves only the parts below it. Eleven deliberate bugs in a scratch copy (signs,
  rotation order, a wrong parent, a wrong socket, a dropped field) were all caught.
- Seen on the menu: the v3 runner stands on the floor. Not seen: the straight-limbed swing
  in a run, which M4.15b replaces anyway.

**2026-11-13 note (M4.15 assets):** generated by `tools/kit_runner.py` (imported last by
`kitgen.py`) from the concept sheet in `docs/42run_concept.png`: top bun, oversized hoodie
with a small 42 on the chest and a big one on the back, striped sleeves, teal headphones,
a teal crossbody pouch, baggy cuffed cargo joggers, chunky sneakers. 9 meshes, about 2,440
triangles, against about 350 for the v2 runner. The v2 parts stayed until M4.15a landed, so the
game was unchanged by the assets alone.

### M4.16 Kitten v2 rig

**2026-11-13 note (M4.16a to d, as built):** written by Claude at the
user's request, in one sitting.
- One mechanism carries all four parts. A pose is given as targets: how high the hips ride,
  how the spine is pitched, where the head looks and where the four paws are. The leg angles
  are solved from that with the runner's `solveLeg`, the front legs through its mirror image,
  since an elbow points back where a knee points forward. Two sets of targets blend into a
  third that still stands on the floor, so the stand, the sit and the gallop need no special
  cases between them.
- The spine moves the shoulders, so a front paw's place is given against the shoulder's place
  at rest and the solver is told where the spine has carried the shoulder to. A planted
  front paw stays put while the back arches over it.
- The gallop is a half-bound on one phase: the front paws land at 0 and 0.1 of the cycle, the
  hind pair at 0.5 and 0.53, each planted for a tenth of it, with a gathered and a stretched
  flight between. The paws use the runner's path. Stride 1.4 m, contact 0.14 m: 5.7 cycles a
  second at 8 m/s, and a paw is down for 18 ms.
- The sit is the reference pose's numbers as targets: hips 13 cm down and pitched 45 degrees
  back. The front paws slide 3 cm back as it sits, because the shoulders come back with the
  spine and the kitten is placed by its hips.
- The turn and the tail are six `math::Spring`s. The body yaws toward the sideways speed, the
  head toward how far the target lane still is and on a faster spring, so it leads. Each tail
  link chases its angle on a softer spring than the one before.
- Deviations from the entry above. The tail's targets hold against the hips' rock itself, not
  its rate, and the sweep trails the sideways speed, not the acceleration: both are exact at
  any step where a rate taken by difference is not. `CatPose` has a `yaw` for the whole body
  and no separate yaw for hips and chest. The old bob, nod and clock wag did not carry over
  as they were: the gallop replaces the first two and the wag is the idle sweep.
- The three `cat_*` meshes and their two sockets left the kit: 94 meshes, 12,010 triangles,
  23 attach points. The game draws 18 kitten parts where it drew 3: 976 draws on the menu.
- Measured by the tests, on the real meshes where it says fur: a planted sole moves under
  3 mm through a contact at 3, 8 and 16 m/s; nothing of the fur is more than 1 cm under the
  floor anywhere in the gallop or the blend into it; seated, the paws and the rump are on the
  floor and nothing sinks on the way down or up. 32 deliberate bugs in a scratch copy, all
  caught after two cases were added.
- Seen: a strip of twelve poses drawn from the real rig. Not seen: the game.

**2026-11-13 note (M4.16 assets):** generated by `tools/kit_cat.py` (imported by `kitgen.py`
after the runner, sharing its loft helpers) from the concept sheet's companion. 12 meshes,
2,726 triangles, against 112 for the v1 cat: kit 97 meshes, 12,154 triangles, 25 attach
points. In the stand pose the kitten is 0.53 m to the ear tips and 0.43 m from nose to rump,
about the v1 cat's size, with a kitten's big head on a shorter body. The v1 parts stay until
M4.16a lands, so the game is unchanged by the assets alone. No new swatch: the fur is
`cat`, the chest, belly and muzzle `chair_black`, the socks `tea_cream`, the eyes `gold`
(the sheet's amber, where `cat_eye` is a yellow-green), the inner ears `hair`, the nose
`terracotta`. Drawn as parts, it costs 18 draws and 12 mesh binds where the v1 cat costs 3.

### M4.17 Interface v2

**2026-11-13 note (M4.17, two earlier decisions reversed):** the note under M4.14 kept text
as glyph meshes and the interface out of textures. The mockups ask for small mixed-case
text, down to 2 canvas units, which is 22 pixels at 1080p. A mesh has no smoothing there
without multisampling, and a bitmap is sharp at one size only. A distance field is neither:
one atlas, smooth at every size, and the same per-pixel distance draws the panels, the
cut corners and the outlines. So the interface gets one quad shader for shapes, text and
pictures. The HUD pass stays where it is, after the post pass, untouched by the grade.
M4.13 matters less after this: only the wireframes and what is left of the glyph meshes
gain from it.

**2026-11-14 note (M4.17a, as built):** the pass, `UiQuad`, `unitQuad` and `setVec4` are the
user's. The two shaders were written by Claude at the user's request ("write ui shaders for
me"), and so were the comments on the passes.
- `endFrame` is now six private passes in call order: sky, objects, post, wireframes,
  interface, HUD. Each one's comment says which GL state it leaves for the next.
- The quads draw onto the window after the wireframes and under the glyphs, with a fourth
  program, blending on, on one unit quad bound once. Nine uniforms: `uProjectionMatrix` and
  `uPixel` once a frame, then `uRect`, `uFillLeft`, `uFillRight`, `uBorder`, `uCut`,
  `uBorderWidth` and `uRadius` per quad. A quad is one draw call in the stats.
- `setVec4` goes through `Uniform4fv` with a count of 1, so the loader gained no entry.
- Deviation from the brief: the outline is not a `mix` of the border and the fill. That
  tints the edge pixels with the border colour even at width 0. The fill covers the inner
  coverage and the outline the ring between the two; they are summed by alpha and the
  colour is divided back out, because the pass blends with straight alpha.
- The shape is half a pixel smaller than its quad, so the outer half of the edge ramp is
  not clipped. The radius and the cuts are clamped to the short half-side.
- Known limit: two translucent quads that share an edge show a one-pixel seam, each
  covering half of the shared pixel. The mockups' panel is a solid part and a fade side by
  side; overlap them by 0.2 units, or give `UiQuad` a gradient that starts partway in M4.17c.
- Bad input needs no guard: a zero size draws nothing and a negative one is culled.
- Seen: the mockup's panel, both buttons, the chips, the separator and the avatar frame,
  plus five stress shapes, in one window on a retina display, in a scratch copy. Not seen
  by Claude: 1280 x 720 and 3840 x 2160, and any driver but macOS.
- Tests: two cases in `test_renderer` for the pass, one in `test_primitives`, `setVec4` in
  `test_shader`. The pass was broken 26 ways in a scratch copy and the tests caught all 26.

**2026-11-14 note (M4.17b, as built):** the engine side and the glyph branch of `ui.frag` are
the user's. `tools/fontgen.py`, the atlas and the metrics are Claude's. Of `Font`, the user
wrote the interface and the skeleton; the parsing, `width` and `draw` were written by Claude at
the user's request ("finish font parsing for me", "finish draw for me").
- Deviation: `Font` lives in `src/engine/`, not in `src/game/`. It knows nothing of the game.
- Deviation: `UiQuad` has no separate glyph mode with its own shader path. It has a
  `source`, `Shape` or `Glyph`, and the two differ in one number: where the distance to the
  edge comes from. Everything after it is shared, so text takes an outline and a weight from
  the same code as a rectangle.
- The distance: `(0.5 - value) * 2 * spread - weight` texels, times the quad's width over the
  cell's width in texels, which is canvas units per texel. Without that last factor the edge
  is soft at one size and jagged at another.
- The spread is `Renderer::kUiAtlasSpread`, uploaded once a frame, not a constant in the
  GLSL. `Font::parse` refuses a file whose spread differs, so the atlas and the shader
  cannot drift apart unseen.
- One face, SemiBold. A lighter or bolder one is a `weight` in em, about 0.02 each way; the
  stems are 0.11 em wide. No kerning.
- Text is sized by the height of a capital, as `Hud::drawText` is. A capital is 0.7012 em.
- The atlas is on texture unit 4, linear. The palette and the mask stay nearest.
- `Game` loads the font and nothing draws with it yet: that is M4.17c.
- Seen: the mockup's menu strings with rulers on the baseline, the cap height and the
  measured end, in one window on a retina display, in a scratch copy. Sharp at capitals of
  1.7 and of 16 units. Not seen by Claude: 1280 x 720 and 3840 x 2160, and any driver but
  macOS.
- Tests: `tests/test_font.cpp`, and the atlas' unit, filter and uniforms in `test_renderer`.
  The parser was broken 35 ways in a scratch copy and the pen 37 ways. All were caught but
  one equivalent change and one that does not compile.

**2026-11-14 note (M4.17c, as built):** written by Claude at the user's request ("implement
step for me").
- `game::screens` draws with `engine::Font` and `submitUi`. A screen is eight shapes (the
  panel's two parts, the separator's two, two buttons, two key chips) and one quad per inked
  character. The words, the colours and the grid are constants in `screens.hpp`.
- The run's meter, still glyph meshes, is drawn while running only. A screen shows the
  distance and the coins on its panel. The inspector's walk through a stopped run keeps it.
- Numbers get a comma between thousands: `groupedNumber` and `metersText`, into a fixed
  buffer. `metersLine` and the capital-only prompts are gone.
- Deviation from the mockups: one grid for the lower half of all three screens, where the
  mockups differ by a unit or two. The game over keeps a higher label row of its own,
  because its distance is taller than the other numbers and would grow up through them.
- Deviation: the headings are smaller than in the mockups. Barlow Condensed is wider than
  the mockups' face, and at their sizes "42RUN" and "GAME OVER" ran off the solid part of the
  panel. Capitals of 14.3, 10 and 8.2 units.
- The second column starts at a fixed x, or four units right of the first number when that
  is long, so "12,345 m" does not run into the coins.
- No best yet: the menu shows no "PERSONAL BEST". A record: "NEW BEST" in the accent, in
  place of the best line.
- The post looks behind the screens are lighter. The panel carries the text, so the picture
  beside it keeps its colour: tint 0.7 and saturation 0.9 behind the menu and the pause, a
  lean to red at half saturation behind the game over.
- The panel's two parts overlap by 0.2 units, the seam M4.17a's note warns of.
- The top-left corner is free for the portrait and the bubble of M4.18.
- Seen: the three screens and a record, each forced in a scratch copy, in one window on a
  retina display, beside their mockups. Not seen by Claude: 4:3, 21:9, 1280 x 720 and
  3840 x 2160, where the tests say the layout does not change, and the screens reached by
  playing.

**2026-11-14 note (M4.17c, the keys):** asked for by the user after seeing the screens, and
written by Claude ("do it for me"). Space alone confirms: start, resume, retry. Escape
pauses a run and resumes it from the pause, and does nothing on the menu or on game over. Q
quits from every screen: the menu, a pause and a game over. In a run it does nothing. So
the menu is seen once, when the game starts: nothing leads back to it, and `Game::enterMenu`
is gone. Enter is left to the inspector's next slot. For that the platform has a `Q` key in
its three backends, `MenuInput` a third edge, `resume`, and the key chips read "Space" and
"Q". The Win32 and X11 mappings are built and tested by CI only: nobody has pressed Q there.

**2026-11-15 note (M4.17b, the atlas' resolution):** the user saw artifacts in the N of the
title: blunt notches where the diagonal meets the stems. One distance per texel cannot hold a
corner sharper than the texels are fine, and the title is drawn at 290 pixels to the em from
an atlas of 64 texels to the em. `tools/fontgen.py` now builds 128 texels to the em, in a
1024 x 1024 atlas, 3 MB. A probe that draws the N as the shader does, beside the true
outline, counts 83 pixels off by more than a quarter at 64 texels and 17 at 128. The spread
stays 8 texels, the renderer's constant, so no engine code changed; it is a sixteenth of an
em now, which still covers a weight of 0.02 em and text down to an em of 16 pixels. Not
taken: a multi-channel field, which keeps corners sharp at any size but needs an outline
tracer in the tool and a median in the shader. Not seen on screen by Claude: the capture
could not bring the game's window in front of a full-screen editor.

**2026-11-15 note (M4.17d, the run hud):** redesigned on the way, after `docs/ui_hud.png`: a
dark plate in the top-right corner with two cut corners, the distance in cream with a small
"m", a thin rule, a coin mark and the coins in amber. It is `screens::drawRunHud`, a fourth
function beside the three screens, and the one piece that hangs from the canvas' right edge.
The numbers were measured off the mockup at 9 pixels to the canvas unit. The font's digits
are proportional, 0.27 em for a 1 and 0.46 em for a 4, so a number that counts ten times a
second would shimmer: every digit is centred in a cell as wide as the widest, and the line
is laid out from the right. Quads draw in submit order, so the content is measured first and
the plate submitted before it; the plate is 44 units at the least, which holds "9,999 m"
with "999" coins, and grows to the left past that. The coin mark is a square quad with four
equal cuts, a regular octagon like the coin in the scene, with a ring and a "42". The user
wrote the constants, the three helpers for steady digits and the calls; `coinMark` and the
body of `drawRunHud` were written by Claude on request. Gone with it: `game::Hud`,
`Renderer::submitHud` with its list and pass, `FrameStats::hudElements`, the 37 glyph
meshes of `assets/hud/`, `tools/digits.py` and `tests/test_hud.cpp`; 39 suites are left.
The frame has five `UseProgram` calls where it had six. One thing the HUD pass did on the
side went with it: it turned the depth test back on at the end of the frame. `beginFrame`
enables it for every frame anyway, so the tests now say that the test is off from the post
pass to the frame's end. The canvas kept its getter, since the run hud needs the right
edge and the renderer the projection, under names that say what it is: `kCanvasHeight` and
`canvasWidth()` for `kHudHeight` and `hudWidth()`. Not seen on screen by Claude.

### The order of the steps

**2026-11-12 note (order, revised):** with M4.10 to M4.12 done, the order of everything
still open is the list in "What is next" at the top of this file. The note below is how
the three got ahead of the rest.

**2026-11-12 note (order):** M4.10, M4.11 and M4.12 go before the remaining M4 steps, at the
user's request: daylight first (data only, no shader change), then the sky, then glass, which
needs the sky behind it. M4.8 slide, M4.3 instancing, M4.4 shadows and M4.6 post-process
follow. M4.12 and M4.6 both add a pass to the frame; M4.12 comes first, so M4.6 wraps it.

### M4.19 Housekeeping

**2026-11-15 note (M4.19a, the docs):** PLAN.md had grown to 1995 lines, 1062 of them dated
notes, and its 30 open boxes sat between walls of as-built text. A script moved 99 notes
here, one heading per step, with the quote marks dropped and nothing else changed; the plan
fell to about 1000 lines. Two notes stayed in the plan because they argue for steps still
open: why M4.6d, and the look of M4.18. In the plan itself: "Where it stands" and "What is
next" are of today; the layout, the key list, the quit key and the appendix follow the code;
M4.11, M4.15 and M4.17 are ticked, and their open children M4.11b, M4.15d, M4.17d and M4.17e
are entries of their own; M4.14 lost its box, since M4.18a absorbed it; M4.13 became
optional, because the interface quads smooth their own edges; M4.17d is no longer optional,
because it is what lets `game::Hud`, the HUD pass and the glyph meshes go. The audit behind
all this, and the five steps after this one, are the M4.19 entry.

**2026-11-15 note (M4.19b, the stale and the dead):** Every comment on the list follows the
code again. `Key::R` left the enum, the key table and the three backends. The four chunk tags
live in `src/game/tags.hpp` as `kKitTag`, `kStartTag`, `kFeatureTag` and `kOutdoorTag`, and
no tag is a literal in `src/` any more; `Generator` lost its three. `engine/lighting.hpp` is
gone: `toonRamp` and its five constants had no reader but the tests, and the
`DirectionalLight` struct held one vector, so the renderer keeps
`Renderer::kDefaultLightDirection` and `setLightDirection` takes a `Vec3`. The setter stays,
though the game does not call it yet. `tests/test_lighting.cpp` keeps a mirror of
the ramp of its own for the spirit house check, and still pins the five numbers in the text
of `objects.frag`. Kept on purpose, though only tests read them: `math::transformDirection`,
`cellGlyph`, `Kit::attachments` and `Generator::producedChunks`. The six constants written
`= x` are `{x}`.

**2026-11-15 note (M4.19d, the test support):** 24,000 lines of tests had grown copies. Into
`tests/support/` went: the approximate matchers and the vector and matrix printers
(`approx.hpp`, three and five copies); the shipped renderer and font (`assets.hpp`) and the
shipped kit, tuning and a chunk resolved against a kit (`game_assets.hpp`), two headers
because `test_font` links no game code; what the runner's and the kitten's rig tests shared
(`rig.hpp`); and the uniform names with their locations (`uniforms.hpp`), which the shared
fake, the renderer tests' fake and the interface capture each spelled out. `test_game.cpp`,
3,686 lines, became four files over `game_harness.hpp`: the run, what a frame submits, the
states, the day's clock. `test_renderer.cpp`, 2,451 lines, became three over
`renderer_fake.hpp`: the frame and its lists, the interface, the passes around the lists.
The splits were checked by count: 42 cases and 15,581 assertions in the game tests, 17 and
2,077 in the renderer tests, before and after. Three hand-rolled temp directories use
`TempDir`; tags read `[layer][topic]` with `[assets]` on what reads shipped files; titles
that named Enter, the R key, the old HUD or placeholders say what is there now. 44 suites.
Left as it was: 27 cases of `test_game.cpp` tagged `[game][assets]` with no topic, since
the file is the topic. Most of this was done by three subagents on a written brief and
checked by Claude with the build, ctest, clang-format 21 and clang-tidy 21 on macOS; MSVC
and GCC see it first in CI.

**2026-11-15 note (M4.19e, the tools and CI):** `kitgen.py` was the core, 300 lines of asset
definitions and the entry script at once, with four late imports to break the circle it made
with its piece modules. It is three now: `kit_core.py` (the palette, the transforms, `Mesh`,
the primitives, the registry), `kit_base.py` (the v0.1 pieces, a piece module like the other
four) and a 130-line `kitgen.py` that builds the kit in the old order and exports.
`common.py` holds the paths, the kit readers, `CONTEXTS` and `num()` that up to eight tools
each spelled out. Every generated file came out identical: bytes for the 94 meshes,
`kit.json`, `kit.txt`, the chunks, the BMPs and the font, pixels for the two PNGs, which
Pillow never encodes the same way twice. `S()` and `cbox()` had no caller and went. The four
swatches no mesh uses stayed: `kit.json` lists every swatch and the palette image would
change. The freshness check is `tools/assets.py --check`: it runs the five generators, then
compares the tree with what it held before, and puts it back. A file whose bytes or pixels
changed, a new file, and a file no generator wrote all fail it; the last kind is how a
leftover like the old `assets/hud/` would have shown. It is in CI's lint job, on Linux,
while the assets are made on an arm64 Mac: if the two ever disagree in the last digit of a
vertex, the step will say which line. `make assets`, `make lint` and `make tidy` wrap the
recipes that lived in CLAUDE.md and in memory. clang-tidy findings fail the Windows job
since this step, by the user's decision: `cmake/tidy.cmake` passes `--warnings-as-errors=*`,
and `.clang-tidy` keeps them warnings for the editor. The whole tree was clean under it on
macOS before the switch, and the first Windows run with it was green. The tool split was
done by a subagent on a written brief and checked by Claude by rerunning every generator.

**2026-11-15 note (M4.19e, the first run on Linux):** the freshness check failed its first
CI run, on one file: `assets/fonts/ui.txt`, the advance of the space, 0.1992 em in the tree
and 0.2000 on Linux. Not the last digit of a vertex after all. Pillow lays text out with
Raqm where its wheel finds FriBiDi, as on the Linux runner, and with its basic layout where
it does not, as on the Mac the font was made on. Raqm reports an advance to a fraction of a
pixel; the basic layout rounds it to a whole one, 102 of 512 here where the font says
102.4. `fontgen.py` now asks for the basic layout by name, so both machines write the file
the tree holds. The atlas itself was identical on both. The check also counts the lines
that differ now, since the first run named only the first.

**2026-11-15 note (M4.19f, the parsers):** three small things, one of them a real hole.
`std::from_chars` reads `inf` and `nan` as floats, and a nan passes every range check after
it, since `value < low || value > high` is false on both sides: `difficulty.maxSpeed nan`
loaded, and so did a room with `daylightFactor nan`. `engine::parseNumber` now refuses a
float that is not finite, for every parser at once; only the font had its own check, and it
went. `engine::atLineEnd` replaces the four spellings of "nothing but blanks is left"; it
takes the view by value, so asking does not consume. And an error about the whole file
names no line: `kit.txt: no assets` where it said `kit.txt:0:`, `x.chunk: no 'tag' line` and
`x.obj: no faces` where they carried the number of the last line, which had nothing wrong
in it. Tests pin all three, with the nan cases in the kit, the chunks, the OBJ loader and
the tuning file.

**2026-11-15 note (M4.19f, the texture units):** a sampler uniform and the bind of its
texture each carried the unit as a bare literal, two lines apart: 0 the palette, 1 the mask,
2 and 3 the scene's color and depth, 4 the font atlas. Five private constants of the
renderer name them, so a pair cannot drift. The post pass bound the scene's textures with
raw `ActiveTexture` and `BindTexture` calls on the target's ids; `RenderTarget` has
`bindColorTexture(unit)` and `bindDepthTexture(unit)` now, the same two calls
`Texture::bind` makes. The target does not hold `Texture` objects: its textures are made
empty at the window's size, one in a depth format, and a `Texture` is built from an image.

**2026-11-15 note (M4.19f, the leg solver):** `solveLeg` and `LegAngles` sat in
`character.hpp`, and the kitten's four legs use them, so `companion.cpp` included the whole
runner for one function. They are `game/leg.hpp` and `leg.cpp` now, with `kMinReach`
private to the solver. Its test case moved out of `test_character.cpp` into
`test_leg.cpp`, which builds no rig and reads no kit. 45 suites.

**2026-11-15 note (M4.19f, the renderer's plain types):** seven structs sat in front of the
`Renderer` class, so a file that wanted one of them got the mesh, shader, texture and render
target headers with it. They are three small headers now: `engine/frame_stats.hpp`
(`FrameStats`), `engine/scene.hpp` (`BrightnessZone`, `PointLight`, `Sky`, `PostSettings`:
what the game tells the renderer about the scene) and `engine/ui_quad.hpp` (`UiSource`,
`UiQuad`). `renderer.hpp` includes all three, so nothing else had to change at once.
`game/sky.hpp` and `app/frame_reporter.hpp` include the one they need. `engine/font.hpp`
declares `class Renderer;` and `font.cpp` includes the real header, since `Font::draw` only
takes a reference. Not done, and optional: `collectibles.hpp`, `inspector.hpp`,
`screens.hpp` and `game.hpp` include the renderer for `Renderer&` parameters and could
declare it the same way.

**2026-11-15 note (M4.19f, `Game::render`):** a hundred lines doing six jobs became seven
calls. Five private helpers took the inline blocks: `applyAtmosphere` (sky, fog, post),
`submitChunks` (the placements, a brightness zone per slot, their lights), `applyLights`
(the 64 nearest the player), `submitActors` (the runner and the kitten at the blended feet)
and `drawInterface` (the run hud, then the state's screen). A `FrameLights` struct carries
the gathered lights between them, on the stack as before. The rule for who submits is that
whoever owns the mesh does: the game owns the registry, so it submits every kit mesh, and
the inspector keeps its own wireframe cube. `CollectibleField::submitPops` was the odd one,
taking the game's registry as a parameter; the field now hands out `pops()` and
`transformOf(pop)` and no longer includes the renderer. The user declared the helpers and
`FrameLights`; the bodies and the pops were written by Claude on request. Raised on the way
and left for a step of its own before M4.3: a `GameView` that owns the meshes, the font and
the look of a frame, since `Game` holds four jobs in 27 members.

**2026-11-15 note (M4.19f, the kit's factory):** `Kit` was the last type but one that
loaded in two phases: `Kit kit; kit.load(path)` returned false on an object that already
existed, so the class carried a `clear()` and a promise that a failed load leaves no
half-read table. `Kit::parse(text, name)` and `Kit::load(path)` are static now and return
`std::optional<Kit>`, the pair `engine::Font` has; the parse builds into a local kit, so
the promise holds by construction and `clear()` is gone. `Kit` is move-only. Placements and
obstacle specs hold `const KitAsset*` into its vector, `Game::create` resolves the chunks
against the kit and then moves it into the `Game`, and a vector's move keeps its buffer; a
copy would have left every pointer in the kit it was copied from, and now cannot be
written. The user set out the constructors and the two declarations; the bodies and the
call in `Game::create` were written by Claude on request. In the tests, 28 call sites go
through `assets::loadKit(kit, path)`, the rig helper parses its text with no temp file,
and the cases that described the two-phase load ("a failed load leaves no partial table
behind") gave way to cases for the pair and for the pointers surviving a move.
`ChunkLibrary::loadDirectory` is the one two-phase load left.

**2026-11-15 note (M4.19f, the kit's line parsers stay members):** tried and taken back the
same day. With `parse` static, the five line parsers could have left the class for free
functions in `kit.cpp` over a file-local struct of the three tables, which would have taken
the grammar out of the header as in the chunk and tuning parsers. Claude wrote it on
request, it passed every test, and the user chose to keep them as private members: they are
the kit's own parsing and read better beside its tables.

**2026-11-16 note (M4.19f, the chunk library's factory):** the last two-phase load.
`ChunkLibrary::loadDirectory(dir)` is static and returns `std::optional<ChunkLibrary>`: it
fills a local library and returns it, so a folder with one bad file gives no library, where
the old form left one holding the files before the bad one. The default constructor and
`add` stay public, since the generator and track tests build libraries by hand. The type is
move-only for the kit's reason: the pool, the generator and the track point at its prefabs,
and `Game::create` moves it into the `Game`. Written by Claude on request. No loader in the
project fails on an object that already exists any more.

**2026-11-16 note (M4.19f, one name per thing):** the runner had three names in the code
and the kitten three. Two of the runner's meant two things and stayed: `Player` is the body
the simulation moves, a lane, a jump and a box, and the rig is the figure drawn on it. The
odd word was Character: generic, not what the meshes or the docs call her, and in the font
code a character is a letter. So `CharacterRig`, `CharacterPose`, `CharacterSkeleton` and
`CharacterMotion` are `RunnerRig`, `RunnerPose`, `RunnerSkeleton` and `RunnerMotion`, in
`game/runner.hpp`. The kitten had the real mix, two words inside one file and a third in
the assets: `CompanionRig` and `CompanionMotion` beside `CatPose`, `CatSidePose`,
`CatSkeleton` and `CatTargets`, over `kitten_*` meshes. All six are `Kitten...` now, in
`game/kitten.hpp`. The tests follow as `test_runner.cpp` and `test_kitten.cpp`, the tool
as `kit_kitten.py`, and the two diagnostics of `Kit::resolve` say "for the runner" and
"for the kitten". The asset names did not change, and every generated file is identical.
Notes above this one keep the names of their day. Done by Claude on request. With it the
six steps of M4.19 are closed.

**2026-11-16 note (M4.20, the view):** raised by the user while `Game::render` was being
split in M4.19f ("Game looks a bit overloaded"), and done as its own step right after the
housekeeping, before the portraits add more drawing. The test for whether it is a real
class and not a namespace with a longer name: it has members. `meshes_` and `font_` were
read by nothing but `render`, so they are the view's now, with the fog range, the three
post settings and `postOf`. `GameView::create(assetRoot, kit)` takes the game's kit, since
an `AssetId` is a position in it; main creates the game, then the view from `game->kit()`.
The view holds no pointer to the game, which lives in an `optional` and moves: the game is
an argument of every `render`. Of the five helpers M4.19f left, three stayed private
members because they read a member (`submitChunks`, `submitActors`, `drawInterface`); the
sky, fog and post settings and the choice of the nearest lights read none and are
file-local functions, and `FrameLights` with its cap went into the `.cpp` with them, so the
header names neither. `Game` gained six getters: `feet(alpha)` beside `camera(alpha)`, so
the blend start that a rebase shifts stays in one place, `runnerRig()`, `kittenRig()`,
`kit()`, `lightTuning()` and `wholeMeters()`, public where it was private. The light tuning
stayed in `Game` so `applyTuning` remains the one door for a reload; M4.6d, which adds
`post.*` keys, is where the view gets tuning of its own. The inspector's cube was left in
`Game` at first, one vertex array where it had owned ninety-five, and the user asked for
that one too the next day (see the note below). The tests: `test_game_render.cpp` is
`test_game_view.cpp`, every `game.render(renderer)` is `view.render(game, renderer)` with a
`harness::makeView(game)` beside the game, and no assertion changed but the count of the
game's own vertex arrays, which is zero. New cases: what `create` loads and releases, a root without the
meshes or the font, one view drawing two games of one kit, and the six getters. The seed
line now prints before the mesh count, since the game is made first. Written by Claude on
request ("make this refactoring for me").

**2026-11-17 note (M4.20, the inspector's cube):** the last GL object in `Game`. The
`Inspector` held the unit cube it outlined the colliders with, and a `render` that
submitted it, so `Game::create` needed a GL context for one vertex array and `game.hpp`
still reached `renderer.hpp` through `inspector.hpp`. Both went to the view:
`GameView::submitWireframes` reads `inspector().active()` and `wireframes()`, both public
already, and draws its own `wireCube_`. The rule of M4.19f holds, whoever owns a mesh
submits it. The inspector is plain state now, trivially copyable, and its tests install no
fake GL and link the game library alone; `game.hpp` reaches no renderer, mesh, font or GL
header, checked with the compiler's `-M` list. The check that the boxes are the colliders
moved to `test_game_view.cpp` and runs through a game in the orbit walk: one draw spans the
player's box and one every live obstacle's, none with the switch off or outside the walk.
A new case pins that making a game, running it and entering the walk hands out no GL id.
Written by Claude on request.

**2026-11-17 note (M4.21, the renderer in passes):** raised by the user the day after the
view ("renderer.hpp still looks overloaded"). The count behind the feeling: 27 data
members for five passes with nothing saying which pass reads which, six setters over twelve
members for the look of a frame, six more members copied from the camera, and two public
names only `renderer.cpp` used. Three pieces, done together.
The header: the public part is three blocks, the frame, what it draws, what it looks like;
`IndexRange` and the list capacity went private, into the object pass.
One value for the look: `Atmosphere` holds the sky, the fog range, the light direction and
the post settings, and `setAtmosphere` replaces four setters. A set replaces all of it, so a
field left out goes back to its default, where the old setters each kept their own; the
game sets everything every frame, so nothing changed for it, and M4.6e can blend two such
values. The two struct members carry `{}` because a designated initializer that leaves out
a member with no default is a clang-tidy error.
The passes: each class owns its shader, its textures and its list and has a `draw` that
says what GL state it expects and leaves, the contract `renderer.hpp` used to state once
for all. Binding a framebuffer is the renderer's alone, so `PostPass::draw` no longer
binds the window. The wireframes stayed in `ObjectPass`: same shader, and they reuse the
view-projection its `draw` uploaded. The full-screen triangle is the sky's and the post
pass's both, so the renderer keeps it and lends it. The texture units are in
`passes/texture_units.hpp`, five samplers on five units across the passes. `Renderer` is
left with nine members. Considered and left out: `Font` and the screens taking a `UiPass`
in place of the whole `Renderer`, about twenty signatures, easy to do once wanted.
The safety net was the three renderer test files, about 1,900 lines against a fake GL that
records the order of calls: they pass with no assertion changed, only the four setters
rewritten as `setAtmosphere`. The passes load in a new order (each pass its shader and then
its textures, where all four shaders came first), and no test minded. New cases: the
atmosphere's defaults and that a set replaces every field; what each pass alone owns and
releases, and that a root without the assets gives no pass. Written by Claude on request.

**2026-11-17 note (M4.22, source directories):** asked for by the user right after the
passes ("too many files in one dir"). 85 files moved with `git mv` and 119 files had paths
rewritten, by one script holding the map from old path to new, which checked that every
unit of the two flat folders was either mapped or meant to stay, that every entry of the
map was hit, and that the CMake source lists equal the `.cpp` files on disk. The groups
follow the include graph as it was, so no folder includes from a later one. Three
placements that could have gone the other way. `aabb`, `lanes` and `lane_occupancy` are in
`world/` and not `play/`: `chunk.cpp` includes the lane grid and the lane grid includes
`chunk`, so apart they would make a cycle. `sky` and `daylight` are in `world/` and not
`view/`: `tuning.hpp` and `game.hpp` need `SkyTuning` and `LightTuning`, and state should
not include from `view/`. `camera` and `font` are in `render/`: the first is the renderer's
input, the second submits quads to it. One wart the layout shows and this step left alone:
`game.cpp` includes `view/screens.hpp` for one constant, `screens::kMaxNumber`. Not moved:
`src/app`, `src/platform` and `tests/`. Nothing in the build but the two source lists
changed: the lint globs are git pathspecs, which cross `/`. Notes above this one keep the
paths of their day. The docstring in `tools/png2bmp.py` named `src/engine/texture` for the
BMP header rules, which are `bmp.cpp`'s; it names `src/engine/data/bmp` now.

**2026-11-17 note (M4.22, the distance cap):** the wart the folders showed, closed the same
day. `game.cpp` included `view/screens.hpp` for `screens::kMaxNumber`, to clamp the best
distance and `wholeMeters`. The number was two facts with one value: the most the game
counts, and the most the screens can write, which also clamps the coins and sizes the text
buffers for nine digits. So they are two constants: `Game::kMaxMeters` is the game's, the
screens keep theirs, and a `static_assert` in `game_view.cpp`, which sees both, holds that
the screens show every distance. The user asked whether to delete the screens' constant
and use the game's there; kept, because `screens.hpp` would have had to include the whole
game for one integer and the coin clamp would carry the wrong name. A second
`static_assert` in `main.cpp`, the only file that sees `app/` and `game/`, ties
`app::kMaxBestDistance` to it. No file of the state includes from `view/` now. Written by
the user; the test of `setBestDistance` names the game's cap. The review found an older
slip in `wholeMeters`: the cap was cast to `float` for the clamp, and a `float` holds
999,999,999 as 1,000,000,000, so the top of the range came back one over the cap. It
is clamped once more as an `int` after the cast. No run reaches it, so no test drives it. The same pass fixed three
shader comments that named `renderer.hpp` and the "HUD canvas" (`post.frag`, `ui.frag`,
`ui.vert`), comment text only, by Claude on the user's word.

**2026-11-17 note (M4.18a, the portraits):** the first piece of the story. The tool and the
atlas are Claude's: `tools/portraits.py` scales the eight 1024 pixel paintings of
`docs/portraits/` to 256 and packs them four by two, alphabetical, row by row from the
top-left, with no metrics file, since `game::Face` has the same order and a cell is
arithmetic. No gutter either: every painting sits on a flat background, so a cell inset by
half a texel never reads its neighbour through the linear filter. The file is
`assets/images/portraits.bmp`, as the plan named it: the user's first `UiPass` loaded
`pictures/ui.bmp`, the tool followed it there, and the user had it moved back the same
day. The picture mode is the third `UiSource`: the edge stays the shape's own distance,
so the radius, the cuts and the outline work unchanged, and only the fill is replaced by
the texel times the fill colour. One quad is a framed face: the outline is drawn over the
picture's outer ring.
The atlas is on its own unit, the sixth, named to the shader every frame. Colours go
through as painted: the pipeline has no sRGB step and the interface's colours are display
values. The user wrote `UiSource::Picture`, the second texture in `UiPass` and the first
`faceCell`, which read the grid as eight by one and added half a texel to a coordinate that
runs from 0 to 1; Claude rewrote it on request, and then finished the step on request: the
unit, the bind, the branch in `ui.frag` (asked for by name, as the rule for shaders wants),
`screens::drawFace`, and a row of all eight faces on the pause screen as the step's proof,
marked `TODO(M4.18b)`. Seen on screen in a scratch build that put the row on the menu:
eight faces in order, upright, corners cut, no bleed, at 6, 11.7 and 30 canvas units.
Not done: mipmaps. A face is 105 pixels high on a 900 pixel window from a 256 pixel cell,
and it looked clean; the smaller face of M4.18c is where to look again, and
`glGenerateMipmap` is not in the loader. Tests: `test_portraits.cpp` (the atlas' layout and
`faceCell`, each face's cell landing on that painting's background), a picture quad through
the fake GL, `drawFace`, and the pause's row; the count of textures a renderer owns went
from three to four.

**2026-11-17 note (M4.18b, the bubble):** written by Claude on request, game side only.
The mockups' bubble is a dark plate with a thin outline in the accent, one cut corner and
a tail whose outline runs on from the plate's. The shape language has rectangles with 45
degree cuts and no triangle, and a cut is clamped to the short half-side, so a triangle is
half of a square: a square with both left corners cut by half its side is an arrow, the
left half the tail, the right half a body. The body lies over the plate's left edge and
opens the outline there; its own outline, inside the plate, is painted over by a small
box that starts just past the plate's outline. Three shapes, in that order, and a fill
that must be opaque, or the overlap would blend twice. Measured from the two mockups at
900 pixels: the plate 9.4 high and centred on the frame, 1.8 right of it, the text 2.45
in from the left and 3.4 from the right, the name 1.2 high and the line 2.25. The menu's
mockup has no bubble, so the menu has none; the narrator of M4.18c may give it one. The
row of eight faces that proved M4.18a left the pause screen. Seen on screen in two
scratch builds that open on the pause and on game over. `drawSpeech` is public so the
narrator can call it with its own face and line. Tests: the bubble's four quads and their
order, the tail's place, the patch, both text lines against the same text drawn alone,
the width following the line, the accent, and that the shipped lines end on the solid
part of the panel; the test that kept the top-left corner free now holds that only
Mint's corner is above y 82.

**2026-11-18 note (M4.18c, the narrator):** in three pieces, each written by Claude on
request after the user's headers: `Story`, `Narrator`, then the wiring. The lines are
Claude's first draft, 40 of them, each measured against the bubble with the font's own
widths; the longest is 30.3 canvas units of the 32.5 that fit on the solid panel, and the
parser's limit of 28 characters is a rule of thumb under that. `Face` moved from
`view/portraits.hpp` to `story/face.hpp`, so the state includes nothing from `view/`.
The narrator has two layers. A run's line has a hold and a silence after it; a screen's
line lies over it with no clock, and when the screen goes the run's line is back for the
rest of its hold. The pick is not a random sequence but a function of the seed, the event
and how many times that event was picked, mixed by hand (the last steps of MurmurHash3)
and not by `<random>`, whose distributions may differ between standard libraries. Two
things went wrong on the way and the tests caught both. First, the "never twice in a row"
rule compared a pick with the last line of any event, so a pause between two milestones
changed which milestone line came next; it now compares with that event's own last line.
Second, with the shipped tuning the speed steps up at 200 m and the first milestone is at
250 m, inside the seven seconds of that line and its silence, so the milestone was
dropped; a milestone now always speaks, like the start of a run. `Game` raises the events
from `distance()`, so an origin rebase moves nothing, and counts a row of coins as three
pickups each within a second of the one before. The two fixed lines of M4.18b left
`screens.hpp` for the file, and the screens stopped drawing the corner: the view does,
last, with the screen's accent, at 0.7 of its size in a run and not at all in the orbit
walk. So the menu has a line too, which its mockup did not show. Seen on screen in a
scratch build that opens in a run. Nothing raises a near miss yet: M4.18d. Tests:
`test_story.cpp` (the grammar, each diagnostic, the shipped file), `test_narrator.cpp`
(an inline story, no assets and no GL) and `test_game_story.cpp` (each event at its
moment, the replay with and without a pause, the corner as the view draws it).

**2026-11-18 note (M4.18d, what a near miss is):** the plan had the event raised by an
obstacle passed in the next lane, or cleared by a jump with 5 cm to spare. The user
brought a better source the same day: not every collision should be a crash, and a hit
from above should only slow the runner (M4.24). That stumble is the near miss: the player
feels it, where a clean pass close by happens all the time and means nothing. M4.18d is
now the small step that ties the two together. The four `near` lines of `story.txt` read
well for it as they are. With the same message came M4.23: coins as the only pickup, in
long lines that arc over the obstacles a jump clears, to draw the player into jumping.

**2026-11-18 note (M4.18c, one size for the messages):** the corner was drawn at 0.7 of its
size in a run, as the plan's "in a run the face is smaller" asked. The user looked at it
and made it one size everywhere (`2dcec06`): a message should read the same wherever it
shows. `drawSpeech` keeps its `scale` parameter, which the view now always passes as 1.

**2026-11-18 note (M4.23, coins in lines and arcs):** the user's idea of the same day,
briefed and then written by Claude on request, with the diagonal added at the user's word
after the first brief left it out. The principle that came out of it: coins are laid along
the path the player takes. Over a hop or a hurdle that is the jump's parabola, and between
two lanes the lane change's exponential ease, both at the speed of the stretch. A straight
diagonal was measured first and does not work: the player reaches 0.55 m to the side, and
no one length keeps a straight line within that at 8 m/s and at 16. Two tests tie each
curve to the real `Player`, stepped at 120 Hz. The lift is a pure function of the distance
to the obstacle, taken from the obstacle's own place and not from its cell; an arc reaches
up to 4.8 m back from its obstacle, so a slot is filled only once the slot after it
exists, and the ring's slots are taken in the order the player meets them, since a line
runs through their edges. The trail is counted in cells, so an origin rebase moves
nothing. A line keeps two coins for after a shift: the first version could end exactly on
a diagonal's last coin and never arrive in its lane, which the tests caught. Only the top
coin of an arc needs the jump (the player's box is 1.7 m tall), so that coin is flagged
and is what the narrator's `coins` line is for; a run that never jumps hears nothing about
coins. The first versions of `lay` and `shiftTarget` were over clang-tidy's complexity
limit and became seven small steps. Seen in a scratch build that opens in a ghost run: a
line in a lane, a line curving to the next lane, coins rising over an obstacle. One thing
the scripted run met and this step left alone: a hurdle that stands a cell after a rising
ramp cannot be cleared by a jump taken on the ramp, since the jump starts from the lower
floor. The arc test runs in ghost mode and counts arcs over level ground. Tests:
`test_collectibles.cpp` rewritten (the two curves, lines, gaps, diagonals, arcs, the
clearances over eight patterns at two speeds, a 2.4 km run with and without rebases) and
`test_game_coins.cpp` (the two scripted runs). With one pickup left, the field asked the
kit for one name through two one-element arrays, so `Kit::resolve` gained a one-name form
that returns the id; the table form loops over it and the diagnostic is written once.

**2026-11-18 note (M4.23, the pop of a taken coin):** the user saw the old pop as something
falling off the runner's back, and that is what it was: the pop stayed at the coin's world
place for 0.15 s and grew to 1.6 times its size, while the runner covered 1.2 m at 8 m/s
and 2.4 m at 16, so it was at its biggest just behind the body. Briefed, then written by
Claude on request. A pop now keeps its z as a distance from the player, so it travels
with the runner and an origin rebase does not touch it; the view places it from the
drawn feet, not the tick's, so it does not shake against the body. It climbs
`kPopRise`, spins at 20 radians/s from the angle the coin had, and shrinks to
`kPopEndScale` 0.1 over `kPopDuration` 0.25 s. Never to 0: the object pass inverts the
model matrix for the normals. It starts exactly as the coin was drawn, hover included.
The first curves were 0.8 m, up fast and then slowing, with the size held for the first
half; the user found that still odd, a big coin hanging at the head before it went, and
asked for more climb while it shrinks. Now both are even over the pop's life and the
climb is 1.5 m, so the coin leaves upwards as it goes. Seen in a scratch build frozen
with three pops in flight: a column over the runner's head that tapers, the top coin a
speck well above it. That ghost run also showed that an arc nobody jumps for floats on
into the camera, which only a ghost can cause in its own lane. The same day the Windows
job of the M4.23 commit failed on three clang-tidy findings in `test_collectibles.cpp`
that version 21 does not report: a generator seeded with a constant (the slots are now
reversed and rotated instead of shuffled), and two comparisons of an `int` with a cast
size (`std::cmp_equal`, `std::cmp_greater`). Tests: two cases for the pop, one over the
field and one over hand-made pops.

**2026-11-19 note (M4.24 and M4.18d, the stumble):** briefed, then written by Claude on
request, tests included. The three questions the plan left open were settled in the brief
and built as recommended. How deep still counts as from above: 0.3 m, measured from the
bottom of the player's box to the obstacle's top. The lowest obstacle is 0.5 m, so a
grounded hit can never pass, and on a 1.0 m hurdle the part of the jump that does not end
the run grows from 45% of its length to 66%. A side clip: no rule of its own, the height
decides. A second hit from above while the first wears off: a crash, or landing on things
would keep the game slow. Two things the plan's line did not say. A `Dodge` is refused by
its name and not by the measure: a `Dodge` is any top above the apex less 0.2 m of
clearance, and at the apex the feet can be 0.2 m under such a top, inside the 0.3 m. And
`Game` now keeps two speeds. Until this step `speed_` moved the player, spaced the
obstacle rows (`gapCellsAfter`) and shaped the coin arcs (`RunShape`); a slot laid during
a slow-down would have had its rows a cell or two closer and its arcs too short for the
speed they are met at. `curveSpeed_` is what the spawners read, `speed_` only moves. The
rule and the factor are `game::Stumble` in `play/stumble.hpp`, the mark is
`Obstacle::spent` with `ObstacleField::spend`, and `Game::meet` is the one place a
contact is judged. The obstacle is not solid: the player comes down through it. With
half speed and 1.5 s, the next row, at least half a second of the curve's speed away, is
met at about 80% of the speed, which a jump still clears. Left alone and noted: two
obstacles of a row touched in the same sub-step, in the air between two lanes, are a
stumble and then a crash; and on a hurdle with an arc the top coin is taken a few steps
before the feet touch, so Mint's line is the coins' and the near miss is dropped, as the
narrator's rules have it. Tests: `test_stumble.cpp` (the rule over hand-made boxes, the
factor over time), a case for `spend` in `test_obstacles.cpp`, and `test_game_stumble.cpp`,
a script that runs as a ghost to an obstacle on level ground and meets it four ways, at
8 and 16 m/s, plus one case that a stumble changes nothing of what is laid ahead. That
last one was checked against the code broken on purpose: rows spaced for the run's speed,
arcs shaped for it, a spent obstacle that still hits. The first version of it passed with
the rows broken, because the slot it watched was laid late in the recovery, where the gap
rounds to the same cells; it now waits for a slot laid at under three quarters of the
speed. The script's first run crashed every time: it turned the collisions on while the
ghost was still inside the obstacle before. `trackOf`, `obstacleAhead` and `flatAround`
moved from `test_game_coins.cpp` to the shared harness. Not checked on screen: there is
no pose yet, so a stumble looks like a run through the obstacle that slows.

**2026-11-19 note (M4.24, the stumble made visible):** the user played the first version
and found it odd, and of four things asked about named three: the runner falls through
the obstacle, the slow-down itself, and that nothing shows it happened. The first version
was a silent change of speed, half of it gone in one step. Three changes, written by
Claude on the same request. The player bounces off the top (`Player::bounce`, at
`Stumble::kBounce` half of the takeoff speed, about 0.3 m of rise), so it no longer
sinks into the obstacle, and the rig's jump pose shows it for free. The spent obstacle
tips over its far bottom edge, away from the player (`Obstacle::fallen`,
`ObstacleField::settle`, a quarter turn in `kTipTime` 0.3 s, slow at first), so the hit
has a visible cause and the thing run through is no longer standing. And the speed eases:
down to `kSpeed` 0.6 in `kDrop` 0.12 s, back up over `kRecovery` 1.2 s, both by a
smoothstep, where it was a drop to 0.5 in one step and a straight line back over 1.5 s.
The rule that tells a stumble from a crash is as it was. Considered and not built: a
solid top the player lands on and runs over. It needs a fall when the player steps off
the far edge, where a grounded player snaps to the floor today, and it would make
landing on things a way to pass them for nothing. Seen in a scratch build with a
scripted jump onto a hurdle, frozen 60, 200 and 450 ms after the hit: the runner above
the crate with its legs tucked, the crate half over, then the runner on the floor past
it. The bounce keeps the player in the air about half a second after the hit, so the
next row is nearer when it lands; with the gaps of the shipped patterns there is still
room for the next jump, but less. Tests: the factor's shape and that it has no step,
`Player::bounce`, the tipping transform, and in the scripted run the bounce, the landing
past the hurdle and the fall of the hurdle.

**2026-11-19 note (M4.25 and M4.6e, one step):** M4.25 was briefed as a crash cooldown: the
screen's keys dead until the runner's fall is at rest, read off the rig's fall clock, with
the retry button dimmed meanwhile. Before writing it the user asked about the fade of
M4.6e and proposed the other way round: make the change of screen smooth, the interface
included, and let the keys be dead while the change runs. That is one rule for every
screen in place of a special case for one, so the two entries became M4.25 in three parts
(the transition and the keys, the look, the interface) and M4.6e points at it. The
cooldown is shorter for it: the game-over screen waits for the seat to land, 0.42 s, and
then comes in over a quarter of a second, where the first brief had a full second. The
dimmed button is gone: a button that is still sliding in does not look ready.

**2026-11-19 note (M4.25, built):** written by Claude on request, all three parts and the
tests. The one clock is in `Game`, because the keys are a rule and state may not read the
view: `enter(next)` is the only place a state changes, and `advanceTransition` runs at
the top of every `update`. Four things came out differently from the brief. The run hud
slides up and out, not to the right: its plate grows to the left with the numbers, so
only the way up has one fixed length. The transition goes on under the orbit walk, where
the brief had it stand still: a pause entered and walked at once would otherwise still be
sliding in, with dead keys, on the way back. A change back before the first has arrived
starts from the mirrored place, so an Escape during a resume does not make the panel jump.
And a key held on every step fires on the step the screen arrives, which is the first
moment it may: the tests measure when a held key first acts and that a press before it is
gone for good, in place of the plan's "counts one run, not two" read literally. The
game-over screen's keys come alive about 0.67 s after a crash on the ground, 0.07 s later
from the top of a jump. `engine::mix` first used `a + (b - a) * t`, and a test caught that
this misses `b` by a rounding at 1; it is weighted now, exact at both ends, so an arrived
look is the state's own to the bit. Seen in a scratch build frozen half way into a pause
and into a game over: the panel half in from the left with its heading cut by the edge,
the hud half out at the top, the picture between the two looks; arrived, the game-over
screen as before. The tests that existed pressed a screen's key on the step after a
change in 87 places; they now go through `harness::press`, which waits for a screen as a
player who sees it does and never waits in a run, and a handful that render right after
a change call `harness::arrive`. New: `test_game_transitions.cpp`, and cases for
`setUiOffset` and `mix` in the renderer's suites.

**2026-11-19 note (M4.8 and M4.15d, dropped):** the user took the slide out of the plan the
day the stumble and the screen transitions went in: "lets dont do slide". With it goes its
pose on the rig, M4.15d, which had no other use. Nothing was built for either: `CellKind`
never had a `Slide`, the patterns never had an `S`, and no `duct` or `shutter` was
modelled. What stays is the `slide` entry of `RUNNER_POSES` in `tools/blender_render.py`
and its column on the runner's render sheet, a reference pose the rig does not use. The
game has three obstacle classes, hop, hurdle and dodge, and M3.9 and M3.12 say so now.
The art pass of M3.8 no longer waits for a fourth.

**2026-11-19 note (M4.23, a smaller coin):** the user asked for coins a little smaller. The
coin was 0.55 m across, as wide as the runner's head, and since M4.23 they come in long
lines. `tools/kit_base.py` builds it at 0.8 of that, 0.44 m, with its thickness and its
notch scaled alike; 52 triangles as before. The pickup sphere, `CollectibleField::kRadius`,
keeps its 0.3 m on purpose: every clearance and every scripted run of M4.23 is measured
with it, and a coin that is easier to take than it looks is the kind way round. The coin
mark on the run hud is its own shape and did not change.

**2026-11-19 note (M4.6d, built):** briefed, then written by Claude on request ("do all
step for me"), the parser lines included, which the plan had marked as the user's. One
thing the plan's line did not say: the run's look could not stay in the view. It was
`GameView::kPost`, and `GameTuning` is state, which includes nothing from `view/`. So the
default lives in `GameTuning::post` itself and `kPost` is gone; the view asks the game
(`Game::postTuning()`). `postOf` became `postOf(state, run)` and returns a value, since a
screen's look is now put together: its own constant with the run's outline. The two
constants lost their `.outline = 0.5`. Ranges: the vignette and the outline 0 to 1;
saturation and contrast 0 to 2, a top chosen only to catch a slip like 13.5 for 1.35; the
two distances 0 or more. The outline's end above its start is the parser's first rule
across two lines: `post.frag` fades the line with a smoothstep over that range, undefined
when it is empty. It is checked after the last line and reported there, so the order of
the two keys in the file does not matter. Seen on the real program: with the game running
on a copy of the file, `post.vignette 1` and `post.saturation 0.2` saved over it turned
the picture gray with black corners on the next frame, the run going on (33 m, then
47 m); then `post.vignette 7` printed `tuning.txt:45: bad post.vignette` once and the
gray look stayed. Tests: the six keys, their ranges and the cross rule in
`test_tuning.cpp`, where the shipped file is still held to the defaults; `postOf` over a
made-up look and `applyTuning` reaching the next frame in `test_game_view.cpp`.

**2026-11-19 note (M3.8, closed, and the ramp):** the user went through what the entry
listed and found one thing to fix, the hurdle past a rising ramp, "and everything else
looks good for me". So M3.8 closes with that fix, and with it M3. The other points
Claude had gathered for the walk (a coin nobody takes flying into the camera, the pattern
weights a first guess) were named to the user and not asked for.

The fault was first met in M4.23, where the scripted jumping run had to go as a ghost
because of it. The `stairs` chunk rises 1 m between 4 m and 6 m; with one clear cell
past the ramp a hurdle could stand with its middle at 7.5 m. A jump over it starts half a
jump's length before it, 2.4 m at 8 m/s, which is on the ramp, about half a metre below
the hurdle's floor: the apex is at 1.8 m, the hurdle's top at 2.0 m. No timing clears
it. Briefed, then written by Claude on request. Past the top of a rising ramp
`ObstacleField` keeps `runUpCells(run)` cells clear: half a jump's length at the curve's
speed, rounded up, 3 cells at 8 m/s and 5 at 16. Nothing may stand there, a dodge
neither: one rule, and a pattern that mixes classes stays whole. Before a ramp and around
a falling one the one cell is enough: a jump that lands on a rising floor only lands
early, and down a ramp it has height to spare. The spawner needed the jump's duration,
which it never had, so `fill` takes the `RunShape` the coins take, moved to
`play/run_shape.hpp` because the coins' header includes the obstacles'; `Game::loadRun`
sets the curve's speed before either spawner runs. The zone is kept slot by slot and cut
at the slot's end, which is safe for `stairs` (top at 6 m, 5 cells, 12 in all) and now
guarded: `tools/json2chunk.py --check` refuses a chunk whose rising ramp tops out less
than 5 m before the far edge. A constant of 5 cells would have done for the shipped
tuning and lapsed in silence with a faster curve or a longer jump in the file. The same
seed lays a different field now in and after the stairs' slots; no test that pins a
layout by seed had to move. Tests: `runUpCells`; the cells that get a piece on `stairs`
and on `stairs_down` over forty seeds, at 8 and 16 m/s; a centred jump over every piece
past a rising ramp starting on that piece's floor; and the scripted jumping run of M4.23
with its collisions on, a minute at each speed with no hurdle ending it or even
stumbled on. The last two fail with the old margin.

**2026-11-19 note (M4.17e, the menu shot):** an optional entry the user picked up after the
art pass; briefed, then written by Claude on request. The plan's line said the camera
stands in front of the runner. The mockup says otherwise, and the mockup is right: the
camera still looks down the track, since nothing is behind the start line to look at, and
it is the runner who is turned round. So the step is a second camera, a turn on the two
rigs and an idle pose. `Game::menuCamera()` is 3.2 m behind her, 1.35 m up and 1.3 m to
her left, looking straight down the track, which puts her at about three quarters of a
16:9 picture and the kitten between her and the middle. The turn is in the pose, not in
the view: `RunnerRig::pose` now builds from the feet point, turned by `RunnerPose::turn`,
and the hips' shift of the fall turns with it; with a turn of 0 the matrices are what they
were to the bit, which the rig's old tests confirm. The kitten turns where it stands. Each
rig takes `facing` from the game, 0 to 1, with no lag of its own, and eases it. The idle
pose lies over everything else by a weight that moves like the run's; its breath has a
clock of its own, since the fall's breath clock must read 0 in a run. No phone: it would
be a new mesh, and bent arms read as waiting. The menu takes the run's look: `postOf`
returns it for `Menu`, because the screen's dark tint would have left her in the dark
beside a panel that carries the text anyway. The hand-over into the first run uses the
clock of M4.25: `Game::menuShot()` is 1 on the menu and falls with `transition()`, the
camera is the chase camera with the menu's mixed in by it, and both rigs get it as their
`facing`. A quarter second for half a turn and four metres of camera is quick; the tests
hold that nothing jumps, not that it is graceful. The constructor runs the two rigs for a
second on the menu so the first frame is settled. Seen on screen in a scratch build: she
stands in the right third facing the camera, hands up in front, the kitten sat at her
feet facing it too, the scene bright beside the panel. The hand-over was not looked at
in stills. Tests: the idle pose and the turn in `test_runner.cpp`, the turn in
`test_kitten.cpp`, and `test_game_menu.cpp` for the shot, the two facing it, the hand-over
step by step and that a retry and a pause never show it. Two older tests counted the
pose's fields and gained one.

**2026-11-19 note (M4.17e, two changes on seeing it):** the user saw the menu and asked for
two things. She was square to the camera; now she turns by `RunnerRig::kMenuTurn`, 145
degrees and not 180, so she stands three-quarter on, turned to the panel. And the kitten
sat 0.65 m to her left and a step toward the camera, as in a run, which on the menu reads
as apart from her; on the menu its place is `kMenuOffsetX` 0.42 m and `kMenuOffsetZ`
0.1 m, in close at her feet, eased by the same `facing` that turns it, and the view asks
the rig for the z (`KittenRig::offsetZ()`). When the run starts it goes back out to its
place over the hand-over and the lane lag after it, about a second in all. Seen on screen
in a scratch build after each change.
The user then asked for the same pose on a pause. Briefed and dropped the same day: a pause
freezes a run in the middle of anything, so she can be in the air, the close camera can sit
inside what she has just passed, and the camera would have to travel back while the run
already goes on. The pause stays as it is.

**2026-11-19 note (M4.3 and M4.4, set aside; M4.18 ticked):** the user took instanced
rendering and the shadow map out of the queue: "will not do, put in ideas for future".
Nothing was built for either. Their entries stay under M4, unticked and marked as ideas,
with what was worked out for them: the draw-call count of 2026-11-12 for the one, glass
kept out of the shadow pass for the other. What is open is the skyline of M4.11b and the
packaging of M5. The same day the parent box of M4.18 was ticked: its four parts had been
done since M4.24, and the box had been left open by oversight.

**2026-11-19 note (M4.11b, the picture):** the plan had the skyline as meshes: low-poly
towers from `kitgen.py`, a pass of their own, a larger far plane and a parallax factor.
The user proposed a picture from an image generator, and that is the better way: the sky
shader reads it by the direction of the ray, so there is no geometry, no second pass and
no far plane to move. Claude wrote the generator's brief (kept in `docs/skyline/README.md`)
and the user came back with the picture the same hour, three tones on white, 2172 by 724.
It is a mask and not a painting because the sky runs from midnight blue to a dusk orange:
`tools/skyline.py` writes everything built into red, the near row into green and lit
windows into blue, and the shader is to colour them from the sky of the hour. The picture
needed three kinds of cleaning, all in the tool: its gray has noise round it, so the tones
are read through two ramps with flat ends; the generator drew thin light lines inside the
temple roofs and a hairline of white round a temple that stands before a tower, which a
closing of a few pixels fills (nine for the near row, where the lines cross, five for the
rest, so the notch of the MahaNakhon tower stays); and the ground at the two ends sat a
row apart, so the last sixteen columns at each end are eased to one profile and the strip
repeats exactly. The windows are not in the picture: a grid of cells over the solid far
walls, lit by a hash of the cell and not by a random generator, so every machine writes
the same file. The strip is 90 degrees by 15: the camera sees 40 degrees to each side, so
the repeat begins just outside a 16:9 window, and the tallest tower stands at about 14
degrees of the 19 the camera sees above the horizon. Tests: `test_skyline.cpp` on the
file. The pass and the shader are part b, the user's.

**2026-11-19 note (M4.11b, the pass and the shader):** written by Claude on request
("implement this step for me", the step being the pass and the shader, so `sky.frag` with
it). `SkyPass` owns the mask as a third texture of the frame's passes, on unit 6, read
linear, since it is magnified on screen. The shader finds the strip by the ray: the angle
round the vertical axis, `atan(ray.x, -ray.z)`, 0 down the track and growing to the right,
over 90 degrees plus a half and through `fract`, so the picture's middle is straight
ahead and it repeats four times round; the elevation over 15 degrees. The texture clamps
at its edges and has no mipmaps, so the wrap in the shader costs nothing: the tool made
the two ends equal. The colours are the sky's own, which is what makes one picture serve
every hour: the far row half way from the horizon colour to the ground colour and never
quite solid, the near row the ground colour a little darker. Both come out of nothing
over the lowest fifth of the strip: far geometry fogs to the horizon colour, so buildings
that began at full strength on the horizon would float on a line. How much the windows
glow is a fourth value of `engine::Sky`, set in the sky's four keyframes and blended like
the colours: 0 at noon, a quarter at dawn and dusk, 1 at midnight. Deriving it from the
outside light was the first thought; a keyframe value is one number to tune and needs no
curve. Seen on the real program at noon, dusk and midnight with the clock stopped: hazy
blue towers with Wat Arun darker before them; black shapes on orange with the first
windows lit; dark shapes with the towers' windows glowing. The repeat begins about 45
degrees to each side and a 16:9 window sees 40, so it is out of the picture; a much wider
window would see the bare ground at the strip's ends. Tests: the pass' uploads and its
unit, the shader's declarations and its two angles against the tool's, the lights by the
hour in `test_sky.cpp`, the view handing them on, and a renderer that fails cleanly
without the mask. The fakes' uniform table grew by two names. The skyline closes the
planned work of M4; what is left is packaging.

**2026-11-19 note (M4.6f, the crease line):** an optional entry the user picked up; briefed
with a warning that it would draw far more than the box edges the plan had in mind, then
written by Claude on request, `objects.frag`, `sky.frag` and `post.frag` with it. The
normal is the world one, which `objects.frag` already had: the test compares neighbours,
so the space does not matter and no view matrix is needed. Three things keep the second
color texture right without an extra GL call. The sky writes the zero vector, packed as
mid gray, since an output a shader leaves out is undefined; the post pass draws no crease
against it, and the depth line has that silhouette anyway. The normal is written with
alpha 0, so the glass draws, blended by source alpha, leave what is under them, while the
solid draws, with blending off, ignore the alpha. And the one clear with the horizon
colour is harmless only because the sky then covers the whole target. `glDrawBuffers` is
the one new entry point, called once when the target is made: the framebuffer keeps the
choice, and the window's is untouched.

The first version compared each pixel with its four neighbours. The user ran it and saw
the lines of the floor flicker. The cause was older than the step: floor tiles are boxes
laid flush, and along every seam the side face between two tiles wins a pixel here and
there against the tops. Those pixels have always been there, a slightly different shade,
which is the thin grid the floor shows. Read as normals each is a 90 degree crease, so
every seam got black dashes that moved with the camera. The rule that cures it asks for
two pixels of face on each side: the neighbour's normal must go on one pixel further, and
this pixel's must also be the one behind it. A one-pixel sliver fails both ways. Seen
before and after on the same piece of floor: black dashes along the seams, then the even
thin lines the floor had before the step. The price is that a face narrower than two
pixels draws no crease, which also quiets far railings; its silhouette still has the
depth line. The thresholds, 0.45 to 0.85 as one minus the cosine, sit between an
eight-sided prism's 45 degrees (0.29) and a box's 90 (1.0), and are constants of the
shader for now. Seen on the real program: lines along the edges of benches, the blocks
of trees, pillars, the arch and the rim of a coin; none between a coin's facets or on the
runner's limbs. Tests: the target's third texture, its attachment and the draw buffers;
the post pass binding the normals on a unit of their own; and each shader's contract,
the sliver rule included. The fakes learned `glDrawBuffers` and one more uniform name.

**2026-11-19 note (M4.13, dropped):** the user picked up the multisampled window, the last
optional rendering entry, and dropped it on the brief. Since M4.6 the scene is drawn into
an off-screen target and reaches the window as one full-screen triangle, and since M4.17
the interface's quads smooth their own edges, so a multisampled window would smooth the
inspector's wireframes and nothing in the game, at the price of a pixel-format change in
three backends of which only one can be checked while CI is out. Two ways to smooth the
game's own picture were named and not taken: a target of twice the size averaged in the
post pass, which would also smooth the outline and the crease line and needs no new GL
entry point; and a multisampled target with a resolve blit, which leaves the lines
jagged, since they are drawn after the resolve from one depth sample a pixel. Either can
come back as an idea; on a display of double density the edges are already fine.

**2026-11-19 note (M3.8, a bench in a tree):** the user saw a bench overlapping a tree in one
of the chunks. It was `open_space`: the left `lounge_bench` at (-4.4, 0, -6.2) stood inside
the `planter_bench` at (-5, 0, -6) and the tree planted in it. Its twin on the right is at
z = -2.2, clear of the right planter, so the left one moved to z = -9.8, the right one's
place mirrored through the middle of the chunk; nothing else is there. A scan of every
chunk for two props whose boxes overlap found eighteen more pairs, all meant or only
boxes: trees in their planters, cars under carports, scooters in a slanted row, and trees
turned on the spot, whose boxes grow. So no check went into the chunk tool: it could not
tell this case from those.

**2026-11-19 note (M4.6d and M4.6f, the user's tuning):** with the crease lines in, the user
tuned the look in the running game and kept two changes: `post.outline` 1.0 where it was
0.5, and the line's colour in `post.frag` a very dark teal, (0.031, 0.088, 0.084), where it
was black. The tuning file must equal the struct's defaults, which a test holds, so
`GameTuning::post.outline` went to 1.0 with it; Claude made that one-number change at
commit time, when the test failed on the file alone.

### M4.26 Housekeeping, the last round

**2026-11-19 note (M4.26):** the user asked what could still be refactored for clarity and
consistency, shaders included, and then asked Claude to fix all of it. Three readers went
through the engine, the game state, and the rigs, the view and the platform; Claude read
the shaders. What was found was mostly duplication, and no dead function. The rule of the
round was no behaviour change, and three things hold it: the suites that pin seeded
layouts and poses to the bit pass unchanged, the shader arithmetic is the same expressions
in the same order under new names, and a capture of the game's window shows the picture as
it was.

Four findings were left alone, on purpose. **The two slot walks:** `ObstacleField::fill`
takes the nearest unfilled slot and `CollectibleField::fill` the slot whose edge is the
frontier. They agree on a contiguous ring, but that was read, not proved, and the walk is
what a seed replays; the coin walk's tolerance got a name and nothing more. **`setVec3`:**
it uploads through `glUniform3f` while `setVec4` uses `glUniform4fv`. The fakes record
single vectors by that call's name, so the change would cost more test churn than it buys.
**The passes' GL state:** the sky pass restores the depth test and the post pass does not.
That is the documented contract (the two passes after the post pass rely on it) and the
call traces of the suites hold it; only the step comments were evened out. **Test-only
accessors** stay as seams; the kitten's `lerp` says so in its comment now.

Two things changed that a reader of the old code should know. The coin's pickup radius was
written twice, as `CollectibleField::kRadius` and as `sphere 0.3` in the kit, and nothing
read the kit's; the field reads it now and a coin without a sphere collider fails
`create` with "game: kit asset 'coin' has no sphere collider". And three status lines
changed their text: "shader: reloaded a.vert + a.frag", "main: OpenGL ..." and, on a failed
reload, "...: not reloaded, the running program stays".

**What was checked, and what was not.** macOS: the build, 56 suites (one new,
`test_input_tracker`), `make lint`, clang-tidy 21 on all 65 changed sources. Linux:
`platform_x11.cpp` passes a syntax and type check against the real Xlib headers with a
stand-in for `GL/glx.h`; it was not linked or run. Windows: `platform_win32.cpp` and
`fs_win.cpp` were changed by hand and read through, and no compiler has seen them. CI does
not run (the Actions quota, since 2026-11-19), so the first Windows build after it returns
is the real check of those two files.

