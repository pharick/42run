# ctest suite on Catch2 v3 (amalgamated two-file form vendored in third_party/catch2).
# Catch2 is compiled once into a static library (it includes Catch2's default main) and linked
# into test executables only; the 42run binary never sees it. No warnings-as-errors on it.
add_library(catch2 STATIC
    ${CMAKE_SOURCE_DIR}/third_party/catch2/catch_amalgamated.cpp)
target_include_directories(catch2 SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party)
target_compile_features(catch2 PUBLIC cxx_std_20)
set_target_properties(catch2 PROPERTIES CXX_CLANG_TIDY "")   # never lint vendored code

# run_add_test(<name> <sources...> [LIBS <extra targets>]): one executable, one ctest entry.
# Every test links engine; add LIBS platform (or game) as needed. LIBS go first so a library
# that itself depends on engine (game) does not make the linker see engine twice.
function(run_add_test name)
    cmake_parse_arguments(ARG "" "" "LIBS" ${ARGN})
    add_executable(${name} ${ARG_UNPARSED_ARGUMENTS})
    target_link_libraries(${name} PRIVATE ${ARG_LIBS} engine catch2 project_warnings)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# M0.7: asset root + readFile. assetRoot() is exe-relative and all binaries land in bin/,
# so the test needs the assets/ copy that the run_assets target puts there.
run_add_test(test_fs test_fs.cpp LIBS platform)
add_dependencies(test_fs run_assets)

# M1.1: GL loader + GL_CHECK, with a faked proc lookup (no context needed).
run_add_test(test_gl_loader test_gl_loader.cpp)

# M1.2: vectors, column-major Mat4, transforms; conventions from assets/README.md + tools/kitgen.py.
run_add_test(test_math test_math.cpp)

# M1.3: ShaderProgram through a fake GL table (compile/link results scripted, no context).
run_add_test(test_shader test_shader.cpp)

# M1.5: OBJ parser on inline snippets and the kit (needs the assets/ copy next to the binaries),
# Mesh through a fake GL table.
run_add_test(test_obj test_obj.cpp LIBS platform)
add_dependencies(test_obj run_assets)

# M1.6: Camera + OrbitCamera (pure math).
run_add_test(test_camera test_camera.cpp)

# M1.7: BMP parser on hand-built files and assets/palette.bmp (needs the assets/ copy), Texture via fake GL.
run_add_test(test_bmp test_bmp.cpp LIBS platform)
add_dependencies(test_bmp run_assets)

# M1.8: normalMatrix, the toon ramp mirror and the default light; spirit_house bands on the
# mesh data (needs the assets/ copy), shader text contract.
run_add_test(test_lighting test_lighting.cpp LIBS platform)
add_dependencies(test_lighting run_assets)

# M1.9: Renderer through a fake GL table (real mesh shaders + palette from the assets/ copy,
# inline meshes): frame setup, sorting by VAO, uniform frequency, stats.
run_add_test(test_renderer test_renderer.cpp LIBS platform)
add_dependencies(test_renderer run_assets)

# M2.1: FrameTimer (pure arithmetic over clock readings).
run_add_test(test_frame_timer test_frame_timer.cpp)

# M2.1: Game skeleton (state machine, run time, placeholder scene) through a fake GL table and
# the assets/ copy.
run_add_test(test_game test_game.cpp LIBS game platform)
add_dependencies(test_game run_assets)

# M2.2: Player (lanes, easing, jump) - pure logic, no GL.
run_add_test(test_player test_player.cpp LIBS game)

# M2.3: Track ring buffer (pure logic); the allocation counter lives in test_game.
run_add_test(test_track test_track.cpp LIBS game)

# M2.4: the .chunk format: grammar and error paths on inline fixtures, every file under
# assets/chunks/ cross-checked against assets/models/ (needs the assets/ copy).
run_add_test(test_chunk test_chunk.cpp LIBS game platform)
add_dependencies(test_chunk run_assets)

# M2.5: ChunkLibrary + Generator (seeded picks, start / feature rules, no allocation) on
# hand-built chunks, plus assets/chunks/ for loadDirectory.
run_add_test(test_generator test_generator.cpp LIBS game platform)
add_dependencies(test_generator run_assets)

# M2.6: Kit, the asset table from assets/kit.txt (inline fixtures via temp files, the real file).
run_add_test(test_kit test_kit.cpp LIBS game platform)
add_dependencies(test_kit run_assets)

# M2.6: collision (strict AABB overlap, sphere test, placement boxes under rotation/scale, the
# player box, findHit scenarios, Track::chunkAt) - pure logic on hand-built data.
run_add_test(test_collision test_collision.cpp LIBS game)

# M2.8: the distance meter: glyph meshes from tools/digits.py (assets/hud/), Hud load + layout.
run_add_test(test_hud test_hud.cpp LIBS game platform)
add_dependencies(test_hud run_assets)

# M2.9: Difficulty (speed and easy-share curves over distance) - header-only, constexpr.
run_add_test(test_difficulty test_difficulty.cpp LIBS game)
