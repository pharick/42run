# ctest suite on Catch2 v3 (amalgamated two-file form vendored in third_party/catch2).
# Catch2 is compiled once into a static library (it includes Catch2's default main) and linked
# into test executables only; the 42run binary never sees it. No warnings-as-errors on it.
add_library(catch2 STATIC
    ${CMAKE_SOURCE_DIR}/third_party/catch2/catch_amalgamated.cpp)
target_include_directories(catch2 SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party)
target_compile_features(catch2 PUBLIC cxx_std_20)
set_target_properties(catch2 PROPERTIES CXX_CLANG_TIDY "")   # never lint vendored code

# run_add_test(<name> <sources...> [ASSETS] [LIBS <extra targets>]): one executable, one ctest
# entry. Every test links engine and sees tests/ for the shared helpers in tests/support/:
# fake_gl.hpp, ui_capture.hpp, uniforms.hpp (the uniform names the fakes share),
# alloc_counter.hpp, capture_stderr.hpp, temp_dir.hpp, fixtures.hpp and approx.hpp for any test;
# assets.hpp for one with ASSETS and platform; rig.hpp and, on top of assets.hpp,
# game_assets.hpp for one that links game; game_harness.hpp for the four test_game* files;
# renderer_fake.hpp, on top of assets.hpp, for the three test_renderer* files. LIBS go first so
# a library that itself depends on engine (game) does not make the linker see engine twice.
# ASSETS: the test reads the assets/ copy that the run_assets target puts next to the binaries
# (assetRoot() is exe-relative). Test-only data under tests/fixtures/ is read in place: its
# absolute path is RUN_FIXTURE_DIR.
function(run_add_test name)
    cmake_parse_arguments(ARG "ASSETS" "" "LIBS" ${ARGN})
    add_executable(${name} ${ARG_UNPARSED_ARGUMENTS})
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
    target_compile_definitions(${name} PRIVATE RUN_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")
    target_link_libraries(${name} PRIVATE ${ARG_LIBS} engine catch2 project_warnings)
    add_test(NAME ${name} COMMAND ${name})
    if(ARG_ASSETS)
        add_dependencies(${name} run_assets)
    endif()
endfunction()

# M0.7: asset root + readFile.
run_add_test(test_fs test_fs.cpp ASSETS LIBS platform)

# The input bookkeeping shared by the backends: plain state, no window.
run_add_test(test_input_tracker test_input_tracker.cpp LIBS platform)

# M1.1: GL loader + GL_CHECK, with a faked proc lookup (no context needed).
run_add_test(test_gl_loader test_gl_loader.cpp)

# M1.2: vectors, column-major Mat4, transforms; conventions from assets/README.md + tools/kit_core.py.
run_add_test(test_math test_math.cpp)

# M1.3: ShaderProgram through a scripted fake GL table (compile/link results, no context).
run_add_test(test_shader test_shader.cpp)

# M2.13: engine/io/parsing.hpp primitives (nextLine, nextToken, parseNumber, parseVec*, parseError).
run_add_test(test_parsing test_parsing.cpp)

# M1.5: OBJ parser on inline snippets and the kit, Mesh through a recording fake GL table.
run_add_test(test_obj test_obj.cpp ASSETS LIBS platform)

# M2.12: engine/primitives (unitCube geometry, upload through the fake GL table).
run_add_test(test_primitives test_primitives.cpp)

# M1.6: Camera + OrbitCamera (pure math).
run_add_test(test_camera test_camera.cpp)

# M1.7: BMP parser on hand-built files and assets/palette.bmp, Texture via a recording fake GL.
run_add_test(test_bmp test_bmp.cpp ASSETS LIBS platform)

# M4.18a: the portrait atlas tools/portraits.py packs: its size, the order of its eight cells
# and that no cell bleeds into the next.
run_add_test(test_portraits test_portraits.cpp ASSETS LIBS platform)

# M4.11b: the skyline mask tools/skyline.py makes: its size, the three masks in its channels,
# the empty top, the ends that meet and the windows on the far towers only.
run_add_test(test_skyline test_skyline.cpp ASSETS LIBS platform)

# M4.18c: the parser of assets/story.txt (what Mint says): the grammar, each diagnostic, the
# two-lines-an-event rule, and the shipped file with every line measured against the bubble.
run_add_test(test_story test_story.cpp ASSETS LIBS game platform)

# M4.18c: the narrator over an inline story: the hold and the silence after it, which events
# get through, a screen's line over the run's, the replay by seed, and no allocation.
run_add_test(test_narrator test_narrator.cpp LIBS game)

# M4.18c: the narrator in the game: which step raises which event, the replay by seed with and
# without a pause, and Mint's corner as GameView draws it on a screen and in a run.
run_add_test(test_game_story test_game_story.cpp ASSETS LIBS game platform)

# M4.23: the coins in a real run: a scripted jump takes the whole arc over a hurdle, a scripted
# lane change takes every coin of a diagonal, at the base speed and at the top speed.
run_add_test(test_game_coins test_game_coins.cpp ASSETS LIBS game platform)

# M4.24: the stumble on its own: the rule that tells a hit from above from a crash, and the
# slow-down's factor over time.
run_add_test(test_stumble test_stumble.cpp LIBS game)

# M4.24: the stumble in a real run: a scripted jump that comes down on a hurdle slows the run
# and goes on, the same hurdle head-on ends it, a Dodge always ends it, ghost mode ignores both,
# and what is laid ahead does not depend on a stumble.
run_add_test(test_game_stumble test_game_stumble.cpp ASSETS LIBS game platform)

# M4.25: a change of screen: the transition and the screen's keys dropped until it has arrived
# (the crash cooldown), the look blended between the two states, the interface sliding in and out.
run_add_test(test_game_transitions test_game_transitions.cpp ASSETS LIBS game platform)

# M4.17e: the menu's shot: the camera close and to the runner's left, the runner and the kitten
# turned to face it, the run's look, and the hand-over to the chase view when the first run starts.
run_add_test(test_game_menu test_game_menu.cpp ASSETS LIBS game platform)

# M1.8: normalMatrix and the default light; spirit_house bands on the mesh data under a mirror
# of the shader's ramp, shader text contract.
run_add_test(test_lighting test_lighting.cpp ASSETS LIBS platform)

# M1.9: Renderer, the frame and its lists, through a tracing fake GL table (real shaders +
# palette, inline meshes): create, frame setup, sorting by VAO, uniform frequency, stats, fog,
# wireframes, brightness zones, point lights. It is split in three, each its own executable;
# support/renderer_fake.hpp is the table and the scene they share.
run_add_test(test_renderer test_renderer.cpp ASSETS LIBS platform)

# M4.17a: Renderer, the interface - the canvas, and the quads of submitUi read back from the
# interface pass's uniforms: the frame's last draws, in submit order.
run_add_test(test_renderer_ui test_renderer_ui.cpp ASSETS LIBS platform)

# M4.6: Renderer, the passes around the lists - the sky (M4.11), the glass tail (M4.12), the
# off-screen target and the post pass with its settings.
run_add_test(test_renderer_passes test_renderer_passes.cpp ASSETS LIBS platform)

# M4.6: RenderTarget through a scripted fake GL table (attachments, completeness, ownership).
run_add_test(test_render_target test_render_target.cpp)

# M2.1: FrameTimer (pure arithmetic over clock readings).
run_add_test(test_frame_timer test_frame_timer.cpp)

# M3.7d: the write-time poll behind the tuning file's hot reload.
run_add_test(test_file_watch test_file_watch.cpp)

# M4.2: FixedStep (the 120 Hz accumulator and its blend fraction, pure arithmetic over deltas).
run_add_test(test_fixed_step test_fixed_step.cpp)

# M4.15c: math::Spring and smoothstep, the helpers behind the runner's dips and lean.
run_add_test(test_spring test_spring.cpp)

# M4.2: mergeInput, and main's frame loop replayed over a Player at 20 to 144 fps.
run_add_test(test_input test_input.cpp LIBS game)

# M2.1: Game, the run itself (create, update, restart, the track, collision, collectibles,
# difficulty, the tuning, the origin rebase) through support/fake_gl.hpp and the assets/ copy.
# It is split in four, each its own executable; support/game_harness.hpp is what they share.
run_add_test(test_game test_game.cpp ASSETS LIBS game platform)

# M2.1: Game, what a frame submits - the scene and the camera, the run hud, fog, brightness
# zones, point lights, the post pass, the blend between steps, no per-frame allocation.
run_add_test(test_game_view test_game_view.cpp ASSETS LIBS game platform)

# M4.7: Game, the screens around the run - the menu, the pause, the game over and the orbit walk.
run_add_test(test_game_states test_game_states.cpp ASSETS LIBS game platform)

# M4.10b: Game, the day's clock - the time of day, and the sky, fog and daylight that follow it.
run_add_test(test_game_time test_game_time.cpp ASSETS LIBS game platform)

# M2.2: Player (lanes, easing, jump) - pure logic, no GL.
run_add_test(test_player test_player.cpp LIBS game)

# M2.3: Track ring buffer (pure logic); the allocation counter lives in test_game.
run_add_test(test_track test_track.cpp LIBS game)

# M2.4: the .chunk format: grammar and error paths on inline fixtures, every file under
# assets/chunks/ cross-checked against assets/models/.
run_add_test(test_chunk test_chunk.cpp ASSETS LIBS game platform)

# M2.5: ChunkLibrary + Generator (seeded picks, start / feature rules, no allocation) on
# hand-built chunks, plus assets/chunks/ for loadDirectory.
run_add_test(test_generator test_generator.cpp ASSETS LIBS game platform)

# M2.6: Kit, the asset table from assets/kit.txt (inline fixtures via temp files, the real file).
run_add_test(test_kit test_kit.cpp ASSETS LIBS game platform)

# M2.6: Aabb (strict box-box overlap, the box-sphere test) - pure math. The player box is in
# test_player, placement boxes in test_lanes (through the validator), the hit test in test_obstacles.
run_add_test(test_aabb test_aabb.cpp LIBS game)

# M2.9: DifficultyTuning (speed and easy-share curves over distance) - header-only, constexpr.
run_add_test(test_difficulty test_difficulty.cpp LIBS game)

# M3.1: MeshRegistry - every kit asset uploaded through the fake GL table, ids in kit order, the
# kit's triangle column cross-checked against the OBJ files.
run_add_test(test_mesh_registry test_mesh_registry.cpp ASSETS LIBS game platform)

# M3.3: the runner's rig - sockets from assets/kit.txt, the distance-driven walk cycle, the
# jump pose blend and the fifteen part matrices (pure math, no GL).
run_add_test(test_runner test_runner.cpp ASSETS LIBS game platform)

# M4.19f: solveLeg, the two-bone leg solver both rigs use (game/rig/leg.hpp) - pure maths.
run_add_test(test_leg test_leg.cpp LIBS game)

# M3.4: the kitten - sockets from assets/kit.txt, the lagging lane follow, bob, tail clock
# and the eighteen part matrices (pure math, no GL).
run_add_test(test_kitten test_kitten.cpp ASSETS LIBS game platform)

# M3.5: collectibles - lane occupancy from the chunk files resolved against the kit by hand, then
# the pooled pickups, rows, score and pops (pure logic, no GL).
run_add_test(test_collectibles test_collectibles.cpp ASSETS LIBS game platform)

# M3.6: the lanes - the lane constants (game/world/lanes.hpp) and the lane grid (game/world/lane_occupancy.hpp):
# mark/at/allFree and the chunk validator of() on hand-built prefabs and the cube fixtures (pure
# logic, no GL).
run_add_test(test_lanes test_lanes.cpp ASSETS LIBS game platform)

# M3.6: the obstacle spawner - kinds from the kit's obstacle lines, patterns on the grid, the
# pooled pieces, hit/tick/occupancy (pure logic, no GL).
run_add_test(test_obstacles test_obstacles.cpp ASSETS LIBS game platform)

# M4.11: skyAt - the four keyframes of the day, the blend between them and across midnight.
run_add_test(test_sky test_sky.cpp LIBS game)

# M4.17c (M4.7 before): the menu, pause and game-over screens - the grid as static checks, the
# grouped numbers, and every quad of each screen read back from the interface pass's uniforms,
# with the glyph quads turned back into the text they spell.
run_add_test(test_screens test_screens.cpp ASSETS LIBS game platform)

# M3.8: the orbit walk - enter on the player's slot, step the ring, orbit through the camera's
# clamps, draw the collider boxes (fake GL for the cube, the real kit for the obstacles).
run_add_test(test_inspector test_inspector.cpp LIBS game)

# M3.7d: the tuning file grammar and the shipped assets/tuning.txt.
run_add_test(test_tuning test_tuning.cpp ASSETS LIBS game platform)

# M2.13: app/options - the command line parsed without printing (every flag, every failure).
run_add_test(test_options test_options.cpp LIBS app)

# M2.13: app/frame_reporter - the once-a-second stats line over hand-fed clock readings.
run_add_test(test_frame_reporter test_frame_reporter.cpp LIBS app)

# M4.7: app/best_distance - the best-distance file: round trip, missing, malformed, unwritable.
run_add_test(test_best_distance test_best_distance.cpp LIBS app)

# M4.17b: engine/font - the interface font. Its metrics file: a good one, every bad line, the
# shipped assets/fonts/ui.txt. Its pen: widths, the quads of a line read back from the uniforms,
# the three alignments, unknown characters, no allocation.
run_add_test(test_font test_font.cpp ASSETS LIBS platform)
