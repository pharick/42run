// M2.1: game::Game skeleton. State machine and run time are pure logic; create() and render()
// go through support/fake_gl.hpp (Mesh upload, Renderer draw calls) with the real assets/ copy.

#include "engine/camera.hpp"
#include "engine/frame_timer.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"
#include "game/chunk.hpp"
#include "game/difficulty.hpp"
#include "game/game.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::FrameStats;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::Input;

namespace {

using fakegl::g;

// ------------------------------------------------------------------ helpers
constexpr float kDt = 1.0F / 60.0F;

// Game and Renderer are move-only without default constructors, so no value_or: abort on the
// failure path instead of leaving an unchecked optional access for clang-tidy to flag.
Game makeGame() {
    std::optional<Game> game = Game::create(platform::fs::assetRoot());
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

Game makeGame(std::uint32_t seed) {
    std::optional<Game> game = Game::create(platform::fs::assetRoot(), seed);
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

Renderer makeRenderer() {
    std::optional<Renderer> renderer = Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

void advance(Game& game, int frames, const Input& input = Input{}) {
    for (int i = 0; i < frames; ++i) {
        game.update(kDt, input);
    }
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Game>);
static_assert(std::is_nothrow_move_constructible_v<Game>);
static_assert(std::is_nothrow_move_assignable_v<Game>);
static_assert(std::is_trivially_copyable_v<Input>);

// ------------------------------------------------------------------ create
TEST_CASE("Game::create loads the placeholder scene", "[game][assets]") {
    fakegl::install();
    const fs::path root = platform::fs::assetRoot();

    SECTION("from the real asset root, starting a run") {
        CHECK(Game::create(root).has_value());
        const Game game = makeGame();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);
        CHECK_FALSE(g.liveVaos.empty()); // owns at least one mesh
    }
    SECTION("fails cleanly when the assets are missing") {
        CHECK_FALSE(Game::create(root / "does_not_exist").has_value());
        CHECK(g.liveVaos.empty());
    }
    SECTION("releases its meshes when destroyed") {
        {
            const std::optional<Game> game = Game::create(root);
            REQUIRE(game.has_value());
        }
        CHECK(g.liveVaos.empty());
    }
}

// ------------------------------------------------------------------ update
TEST_CASE("Game::update advances the run time only while running", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();

    SECTION("accumulates dt frame by frame") {
        advance(game, 3);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(3.0 / 60.0, 1e-6));
        advance(game, 57);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(1.0, 1e-5));
        CHECK(game.state() == GameState::Running);
    }
    SECTION("lane and jump inputs do not change the state yet (M2.2)") {
        advance(game, 10, Input{.left = true, .right = true, .jump = true});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(10.0 / 60.0, 1e-6));
    }
    SECTION("endRun freezes the run time and is idempotent") {
        advance(game, 30);
        const float frozen = game.runTime();
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        advance(game, 100);
        CHECK(game.runTime() == frozen);
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == frozen);
    }
}

TEST_CASE("Game restarts only from game over via input, always via restart()", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    advance(game, 30);
    const float midRun = game.runTime();
    REQUIRE(midRun > 0.0F);

    SECTION("a stray restart press mid-run is ignored") {
        game.update(kDt, Input{.restart = true});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(midRun + kDt), 1e-6));
    }
    SECTION("restart input in game over starts a fresh run") {
        game.endRun();
        advance(game, 10); // sitting on the game-over screen
        game.update(kDt, Input{.restart = true});
        CHECK(game.state() == GameState::Running);
        // The restart frame itself may or may not count; the next ones must.
        CHECK(game.runTime() <= kDt + 1e-6F);
        advance(game, 5);
        CHECK(game.runTime() > 4.0F * kDt);
        CHECK(game.runTime() < 7.0F * kDt);
    }
    SECTION("restart() resets from either state") {
        game.restart();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);

        advance(game, 5);
        game.endRun();
        game.restart();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);
    }
}

// ------------------------------------------------------------------ render
TEST_CASE("Game::render submits the placeholder grid without touching state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();
    advance(game, 10);
    const float before = game.runTime();

    const Game& constGame = game; // render is const: it must compile on a const reference
    renderer.beginFrame(1280, 720, constGame.camera());
    constGame.render(renderer);
    const FrameStats stats = renderer.endFrame();

    // M2.3 scene: the checkered track (two tile meshes) plus the player box -> three VAO runs.
    CHECK(stats.submitted >= 2);
    CHECK(stats.hudElements == 2); // "0 m"
    CHECK(stats.drawCalls == stats.submitted + stats.hudElements);
    CHECK(stats.vaoBinds == 3 + 2); // + the two HUD glyph meshes
    CHECK(g.drawCalls == stats.drawCalls);
    CHECK(game.runTime() == before);
    CHECK(game.state() == GameState::Running);

    SECTION(
        "exactly one draw is the player box: at the player's position, scaled to 0.5 x 1.7 x 0.4") {
        // The box mesh is 0.6 x 0.606 x 0.62 with a bottom-centre pivot, so the model matrix is
        // translate(player) * scale(0.5/0.6, 1.7/0.606, 0.4/0.62): the translation column holds
        // the player's position and the axis columns the scale factors.
        const math::Vec3 pos = game.player().position();
        int playerBoxes = 0;
        for (const math::Mat4& m : g.modelMatrices) {
            const bool scaled = std::fabs(m.at(0, 0) - (0.5F / 0.6F)) < 1e-4F &&
                                std::fabs(m.at(1, 1) - (1.7F / 0.606F)) < 1e-4F &&
                                std::fabs(m.at(2, 2) - (0.4F / 0.62F)) < 1e-4F;
            if (!scaled) {
                continue;
            }
            ++playerBoxes;
            CHECK_THAT(m.at(0, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.x), 1e-5));
            CHECK_THAT(m.at(1, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.y), 1e-5));
            CHECK_THAT(m.at(2, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.z), 1e-5));
        }
        CHECK(playerBoxes == 1);
    }
    SECTION("the box follows the player into the right lane and up into a jump") {
        game.update(kDt, Input{.right = true, .jump = true});
        advance(game, 10);
        REQUIRE(game.player().x() > 0.1F);
        REQUIRE(game.player().y() > 0.1F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 pos = game.player().position();
        const auto it = std::ranges::find_if(g.modelMatrices, [&](const math::Mat4& m) {
            return std::fabs(m.at(0, 3) - pos.x) < 1e-5F && std::fabs(m.at(1, 3) - pos.y) < 1e-5F;
        });
        CHECK(it != g.modelMatrices.end());
    }
    SECTION("the same again on the game-over screen") {
        game.endRun();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        CHECK(renderer.endFrame().submitted == stats.submitted);
    }
}

TEST_CASE("Game::camera is the runner camera from PLAN.md", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    advance(game, 1); // the camera is placed in update

    // (0, 2.5, z + 3) looking at (0, 1.1, z - 8): behind and above, down the track, and it does
    // not sway with the player's x.
    const auto expectCamera = [&](float z) {
        const engine::Camera& cam = game.camera();
        CHECK_THAT(cam.position.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.position.y, Catch::Matchers::WithinAbs(2.5, 1e-5));
        CHECK_THAT(cam.position.z, Catch::Matchers::WithinAbs(static_cast<double>(z) + 3.0, 1e-4));
        CHECK_THAT(cam.target.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.target.y, Catch::Matchers::WithinAbs(1.1, 1e-5));
        CHECK_THAT(cam.target.z, Catch::Matchers::WithinAbs(static_cast<double>(z) - 8.0, 1e-4));
        CHECK(cam.up == math::Vec3(0.0F, 1.0F, 0.0F));
        // The player stands in front of the camera (view-space -Z).
        const math::Vec3 playerInView = math::transformPoint(cam.view(), game.player().position());
        CHECK(playerInView.z < 0.0F);
    };

    SECTION("at the start of a run") {
        expectCamera(game.player().position().z);
    }
    SECTION("stays centred while the player is in the right lane") {
        game.update(kDt, Input{.right = true});
        advance(game, 120);
        REQUIRE(game.player().lane() == 1);
        expectCamera(game.player().position().z);
    }
    SECTION("freezes on game over") {
        game.endRun();
        const engine::Camera frozen = game.camera();
        advance(game, 30, Input{.left = true, .jump = true});
        CHECK(game.camera().position == frozen.position);
        CHECK(game.camera().target == frozen.target);
    }
}

// ------------------------------------------------------------------ M2.3: the track
TEST_CASE("Game runs the player down the track at the curve's speed and keeps the floor under it",
          "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    const game::Difficulty curve{};
    STATIC_CHECK(game::Difficulty{}.baseSpeed > 0.0F);

    advance(game, 120); // two seconds at 60 Hz: at least 2 * base, a little more as speed rises
    CHECK(game.player().z() <= -2.0F * curve.baseSpeed);
    CHECK(game.player().z() > -2.0F * curve.maxSpeed);
    CHECK(game.track().covers(game.player().z()));
    CHECK(game.track().covers(game.player().z() + 3.0F));
    // The camera moved with the player.
    CHECK_THAT(game.camera().position.z,
               Catch::Matchers::WithinAbs(static_cast<double>(game.player().z()) + 3.0, 1e-4));

    SECTION("game over stops the run; restart starts over on a fresh track") {
        game.endRun();
        const float frozenZ = game.player().z();
        advance(game, 60);
        CHECK(game.player().z() == frozenZ);

        game.update(kDt, Input{.restart = true});
        CHECK(game.player().z() <= 0.0F);
        CHECK(game.player().z() > -1.0F);
        CHECK(game.track().backZ() == 0.0F);
        CHECK(game.track().covers(0.0F));
    }
}

TEST_CASE("A steady-state frame allocates nothing", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();

    const auto frame = [&] {
        g.modelMatrices.clear();
        g.drawVaos.clear(); // the fixture's own recording must not grow either
        game.update(kDt, Input{});
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };

    // Warm up: first-frame growth of the draw list and the uniform-location cache is allowed.
    frame();
    frame();

    // 600 frames = 10 s: about 80 m of track, several chunk recycles, lane changes and jumps.
    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        const Input input{.left = i % 97 == 0, .right = i % 61 == 0, .jump = i % 45 == 0};
        g.modelMatrices.clear();
        g.drawVaos.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    }
    const std::size_t allocations = g_allocations - before;
    CHECK(allocations == 0);
}

// ------------------------------------------------------------------ M2.5: generator in the game
TEST_CASE("Game fills the track from the cube pool and reseeds on restart", "[game][assets]") {
    fakegl::install();

    SECTION("every slot carries a chunk tagged cube") {
        const Game game = makeGame();
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->hasTag("cube"));
        }
        // The first two chunks (behind and under the player) are obstacle-free start chunks.
        std::vector<const game::PlacedChunk*> slots;
        for (const game::PlacedChunk& c : game.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::PlacedChunk* a, const game::PlacedChunk* b) {
            return a->zStart > b->zStart;
        });
        CHECK(slots[0]->prefab->hasTag("start"));
        CHECK(slots[1]->prefab->hasTag("start"));
    }
    SECTION("the same seed gives the same track, a different seed a different one") {
        const auto names = [](const Game& which) {
            std::vector<std::string> out;
            for (const game::PlacedChunk& c : which.track().chunks()) {
                out.push_back(c.prefab->name);
            }
            return out;
        };
        Game a = makeGame(1234);
        Game b = makeGame(1234);
        Game c = makeGame(4321);
        CHECK(a.seed() == 1234);
        CHECK(names(a) == names(b));
        // Run both 300 m: the recycled chunks must agree too.
        for (int i = 0; i < 2400; ++i) {
            a.update(kDt, Input{});
            b.update(kDt, Input{});
        }
        CHECK(names(a) == names(b));
        for (const game::PlacedChunk& ch : a.track().chunks()) {
            CHECK(ch.prefab != nullptr); // recycled slots got data from the generator
        }
        // 4321 differs somewhere in the first 300 m (three cube chunks, 30+ picks).
        for (int i = 0; i < 2400; ++i) {
            c.update(kDt, Input{});
        }
        CHECK(names(a) != names(c));
    }
    SECTION("restart draws a new seed and rebuilds the track with data") {
        Game game = makeGame();
        const std::uint32_t first = game.seed();
        advance(game, 600);
        game.endRun();
        game.update(kDt, Input{.restart = true});
        // Run k of a session uses seed + k: a pure function of the first seed, independent of
        // how far the previous run got, so a whole session replays from one number.
        CHECK(game.seed() == first + 1);
        CHECK(game.track().backZ() == 0.0F);
        for (const game::PlacedChunk& ch : game.track().chunks()) {
            CHECK(ch.prefab != nullptr);
        }
        // Deterministic: a second game from the same first seed restarts to the same second seed
        // even though it never ran, and lays out the same track.
        Game twin = makeGame(first);
        twin.endRun();
        twin.update(kDt, Input{.restart = true});
        CHECK(twin.seed() == game.seed());
        for (std::size_t i = 0; i < game.track().chunks().size(); ++i) {
            const game::ChunkPrefab* mine = game.track().chunks()[i].prefab;
            const game::ChunkPrefab* theirs = twin.track().chunks()[i].prefab;
            REQUIRE(mine != nullptr);
            REQUIRE(theirs != nullptr);
            CHECK(theirs->name == mine->name);
        }
    }
}

// ------------------------------------------------------------------ M2.6: collision in the game
TEST_CASE("Running straight ends the run on the first cube in the lane", "[game][assets]") {
    fakegl::install();
    // Every non-empty cube chunk blocks lane 0 at ground level (a slalom cube or the low bar),
    // and only the first two chunks of a run are empty, so a passive run must end within the
    // first few chunks for any seed.
    for (const std::uint32_t seed : {1U, 7U, 1234U, 99999U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            game.update(kDt, Input{});
            ++frames;
        }
        CHECK(game.state() == GameState::GameOver);
        // Past the two start chunks (24 m) but not absurdly far.
        CHECK(game.player().z() < -24.0F);
        CHECK(game.player().z() > -120.0F);
        // The run time and position freeze on game over.
        const float z = game.player().z();
        const float t = game.runTime();
        advance(game, 60);
        CHECK(game.player().z() == z);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("Jumping clears the low bar; dodging passes the wall", "[game][assets]") {
    fakegl::install();
    // Find a seed whose first non-start chunk (the fourth slot: behind, under, next are start
    // chunks) is cube_wall so the scenario is deterministic.
    std::optional<std::uint32_t> wallSeed;
    for (std::uint32_t seed = 1; seed < 200 && !wallSeed; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::PlacedChunk*> slots;
        for (const game::PlacedChunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::PlacedChunk* a, const game::PlacedChunk* b) {
            return a->zStart > b->zStart;
        });
        if (slots[3]->prefab->name == "cube_wall") {
            wallSeed = seed;
        }
    }
    REQUIRE(wallSeed.has_value());
    const std::uint32_t seed = wallSeed.value_or(0);

    // cube_wall: a 0.36 m bar across lanes -2 and 0 at local z = -3, then 1 m cubes in lanes 0
    // and 2 at local z = -9. The fourth slot covers world z in [-36, -24): bar at z = -27,
    // wall at z = -33. Left lane is open at the wall.
    SECTION("no input: the bar ends the run") {
        Game game = makeGame(seed);
        advance(game, 60 * 5); // 40 m
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.player().z() > -28.0F);
        CHECK(game.player().z() < -26.0F);
    }
    SECTION("jump over the bar, then step left before the wall") {
        Game game = makeGame(seed);
        // Run to ~1.5 m before the bar, jump (0.6 s airtime covers 4.8 m), land past it.
        while (game.player().z() > -25.5F) {
            game.update(kDt, Input{});
        }
        game.update(kDt, Input{.jump = true});
        while (game.player().z() > -29.0F) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.left = true});
        while (game.player().z() > -35.0F) {
            game.update(kDt, Input{});
        }
        CHECK(game.state() == GameState::Running); // past the wall in the open lane
        CHECK(game.player().lane() == -1);
    }
}

TEST_CASE("F1 toggles the collider overlay", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    CHECK_FALSE(game.debugDraw());

    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    CHECK(renderer.endFrame().wireframes == 0);

    game.update(kDt, Input{.toggleDebug = true});
    CHECK(game.debugDraw());
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    const FrameStats on = renderer.endFrame();
    CHECK(on.wireframes >= 1); // at least the player box; cubes once a non-empty chunk is near
    CHECK(on.drawCalls == on.submitted + on.wireframes + on.hudElements);

    game.update(kDt, Input{.toggleDebug = true});
    CHECK_FALSE(game.debugDraw());
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    CHECK(renderer.endFrame().wireframes == 0);
}

// ------------------------------------------------------------------ M2.7: game over + restart
TEST_CASE("Game over ignores everything but restart and the debug toggle", "[game][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);
    game.endRun();
    REQUIRE(game.state() == GameState::GameOver);
    const float z = game.player().z();
    const float x = game.player().x();
    const int lane = game.player().lane();
    const float t = game.runTime();
    const engine::Camera cam = game.camera();

    advance(game, 120, Input{.left = true, .jump = true});
    advance(game, 120, Input{.right = true});
    CHECK(game.state() == GameState::GameOver);
    CHECK(game.player().z() == z);
    CHECK(game.player().x() == x);
    CHECK(game.player().lane() == lane);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.runTime() == t);
    CHECK(game.camera().position == cam.position);
    CHECK(game.camera().target == cam.target);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(static_cast<double>(-z), 1e-6));

    SECTION("F1 still works on the game-over screen") {
        game.update(kDt, Input{.toggleDebug = true});
        CHECK(game.debugDraw());
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("endRun twice is one game over") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("The clear colour tells the state apart", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    // render() sets the colour the *next* beginFrame clears with, so the first frame still shows
    // the renderer default; the second one is the game's.
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    const math::Vec3 running = g.lastClearColor;
    CHECK(running == Game::kRunningClearColor);

    game.endRun();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    const math::Vec3 over = g.lastClearColor;
    CHECK_FALSE(over == running);

    game.update(kDt, Input{.restart = true});
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    CHECK(g.lastClearColor == running);
}

TEST_CASE("Ten restarts leak nothing and each starts a clean run", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(100);
    const std::uint32_t first = game.seed();

    const auto frame = [&](const Input& input) {
        g.modelMatrices.clear();
        g.drawVaos.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };
    // Warm-up: one run into a game over and back, so every path has sized its containers.
    while (game.state() == GameState::Running) {
        frame(Input{});
    }
    frame(Input{.restart = true});
    REQUIRE(game.state() == GameState::Running);

    const std::size_t before = g_allocations;
    for (int run = 0; run < 10; ++run) {
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            frame(Input{.left = frames % 50 == 0, .jump = frames % 37 == 0});
            ++frames;
        }
        if (game.state() != GameState::GameOver) {
            game.endRun(); // a run that survived a minute still has to restart cleanly
        }
        frame(Input{});
        frame(Input{.restart = true});
    }
    const std::size_t allocations = g_allocations - before;

    CHECK(allocations == 0);
    CHECK(game.state() == GameState::Running);
    CHECK(game.seed() == first + 11); // the warm-up restart plus ten more
    CHECK(game.runTime() <= kDt + 1e-6F);
    CHECK(game.player().z() >= -0.5F);
    CHECK(game.player().lane() == 0);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.track().backZ() == 0.0F);
    for (const game::PlacedChunk& c : game.track().chunks()) {
        REQUIRE(c.prefab != nullptr);
        CHECK(c.prefab->hasTag("cube"));
    }
}

// ------------------------------------------------------------------ M2.8: the distance meter
TEST_CASE("The HUD shows the distance in every state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    const auto hudGlyphs = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        return renderer.endFrame().hudElements;
    };

    // The HUD is drawn last, so the last `n` draws of a frame are its glyphs, 'm' first. Distinct
    // digits use distinct meshes (VAOs), which is how "16 m" is told apart from "00 m".
    const auto distinctHudVaos = [&](int glyphs) {
        std::set<GLuint> vaos(g.drawVaos.end() - glyphs, g.drawVaos.end());
        return vaos.size();
    };

    CHECK(hudGlyphs() == 2); // "0 m" before the first update
    CHECK(distinctHudVaos(2) == 2);
    advance(game, 60 * 2); // 2 s at 8 m/s = 16 m, still inside the obstacle-free start chunks
    REQUIRE(game.state() == GameState::Running);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(16.0, 0.5));
    g.drawVaos.clear();
    CHECK(hudGlyphs() == 3);        // "16 m"
    CHECK(distinctHudVaos(3) == 3); // 'm', '6', '1' are three different meshes
    // The glyph next to the 'm' is the units digit: at 16 m it must differ from the tens digit.
    CHECK(g.drawVaos[g.drawVaos.size() - 2] != g.drawVaos[g.drawVaos.size() - 1]);

    game.endRun();
    CHECK(hudGlyphs() == 3); // the final distance stays on the game-over screen
    advance(game, 60);
    CHECK(hudGlyphs() == 3);

    game.update(kDt, Input{.restart = true});
    CHECK(game.distance() < 1.0F);
    CHECK(hudGlyphs() == 2); // back to "0 m"
}

// ------------------------------------------------------------------ M2.9: difficulty
TEST_CASE("Speed follows the difficulty curve and resets on restart", "[game][assets]") {
    fakegl::install();
    Game game = makeGame(3);
    const game::Difficulty curve{};
    CHECK(game.speed() == curve.baseSpeed);

    // Drive the player through the start chunks: the speed rises with distance.
    advance(game, 60 * 2);
    REQUIRE(game.state() == GameState::Running);
    // speed() is the value used for this frame's move, computed from the distance *before* the
    // move, so it trails speedAt(distance()) by one frame of ramp: well under 0.01 m/s.
    CHECK_THAT(game.speed(), Catch::Matchers::WithinAbs(
                                 static_cast<double>(curve.speedAt(game.distance())), 1e-2));
    CHECK(game.speed() > curve.baseSpeed);
    // Faster than the constant 8 m/s of M2.3-M2.8 would have gone in the same time.
    CHECK(game.distance() > 2.0F * curve.baseSpeed);

    game.endRun();
    const float frozen = game.speed();
    advance(game, 30);
    CHECK(game.speed() == frozen);
    game.update(kDt, Input{.restart = true});
    CHECK(game.speed() == curve.baseSpeed);
}

TEST_CASE("Sub-stepping keeps collision honest at the clamped dt", "[game][assets]") {
    fakegl::install();
    // A game that has run far enough to be at the speed cap, then one clamped 1/20 s frame:
    // 16 m/s * 0.05 s = 0.8 m, more than the 0.36 m depth of the low bar. Without sub-steps a
    // frame could jump over it; with kMaxStep = 0.3 m each frame is split into >= 3 checks.
    STATIC_CHECK(Game::kMaxStep <= 0.36F);
    STATIC_CHECK(game::Difficulty{}.maxSpeed * engine::FrameTimer::kMaxDelta > 0.36F);

    // Build the exact situation: find a seed whose fourth slot is cube_wall, then place the
    // player 0.5 m before the bar in lane 0 by running at the clamped dt from the start.
    std::optional<std::uint32_t> wallSeed;
    for (std::uint32_t seed = 1; seed < 200 && !wallSeed; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::PlacedChunk*> slots;
        for (const game::PlacedChunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::PlacedChunk* a, const game::PlacedChunk* b) {
            return a->zStart > b->zStart;
        });
        if (slots[3]->prefab->name == "cube_wall") {
            wallSeed = seed;
        }
    }
    REQUIRE(wallSeed.has_value());
    Game game = makeGame(wallSeed.value_or(0));
    // The bar spans world z in [-27.18, -26.82] (box depth 0.62 * 0.6 at z = -27). Run with the
    // clamped dt until the run ends; the hit must land inside the bar, never past it.
    int frames = 0;
    while (game.state() == GameState::Running && frames < 2000) {
        game.update(engine::FrameTimer::kMaxDelta, Input{});
        ++frames;
    }
    REQUIRE(game.state() == GameState::GameOver);
    CHECK(game.player().z() > -27.5F);
    CHECK(game.player().z() < -26.4F);
}
