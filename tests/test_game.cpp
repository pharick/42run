// M2.1: game::Game, the run itself: create, update and restart, the track and the generator
// behind it, collision, the stairs, collectibles, difficulty, ghost mode, the tuning and the
// origin rebase. The state machine and the run time are pure logic; create() and render() go
// through support/fake_gl.hpp (Mesh upload, Renderer draw calls) with the real assets/ copy.
// What a frame submits is in test_game_view.cpp, the screens in test_game_states.cpp and the
// day's clock in test_game_time.cpp; what the four share is in support/game_harness.hpp.

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/renderer.hpp"
#include "engine/time/frame_timer.hpp"
#include "game/game.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/difficulty.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/play/player.hpp"
#include "game/rig/kitten.hpp"
#include "game/rig/runner.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/world/chunk.hpp"
#include "game/world/daylight.hpp"
#include "game/world/kit.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/tags.hpp"
#include "game/world/track.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/fake_gl.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace fs = std::filesystem;
using assets::makeRenderer;
using assets::shippedTuning;
using engine::FrameStats;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::GameView;
using game::Input;
using game::KittenRig;
using game::Obstacle;
using game::PlayerState;
using harness::advance;
using harness::arrive;
using harness::Draw;
using harness::findKittenHips;
using harness::kDt;
using harness::kittenDraws;
using harness::makeGame;
using harness::makeView;
using harness::press;
using harness::runHudQuads;
using harness::speechQuads;
using harness::translationOf;

namespace {

using fakegl::g;

// ------------------------------------------------------------------ helpers
// zStart of the nearest slot: the chunk behind the player.
float backZ(const game::Track& track) {
    float back = -1.0e9F;
    for (const game::PlacedChunk& c : track.chunks()) {
        back = std::max(back, c.zStart);
    }
    return back;
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Game>);
static_assert(std::is_nothrow_move_constructible_v<Game>);
static_assert(std::is_nothrow_move_assignable_v<Game>);
static_assert(std::is_trivially_copyable_v<Input>);

// ------------------------------------------------------------------ create
TEST_CASE("Game::create loads the scene", "[game][assets]") {
    fakegl::install();
    const fs::path root = platform::fs::assetRoot();

    SECTION("from the real asset root, starting a run") {
        CHECK(Game::create(root).has_value());
        const Game game = makeGame();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);
    }
    SECTION("fails cleanly when the assets are missing") {
        CHECK_FALSE(Game::create(root / "does_not_exist").has_value());
    }
    SECTION("is state and rules only: it makes no GL object, and a run needs none") {
        // Everything drawn is the view's (test_game_view.cpp). The fake GL hands out ids from
        // 1, so an untouched counter means no vertex array, buffer, texture or program was made.
        Game game = makeGame();
        advance(game, 30);
        game.update(kDt, Input{.toggleInspect = true}); // the orbit walk is state too
        REQUIRE(game.inspector().active());
        CHECK(g.nextId == 1);
        CHECK(g.liveVaos.empty());
        CHECK(g.liveBuffers.empty());
        CHECK(g.liveTextures.empty());
        CHECK(g.livePrograms.empty());
    }
}

TEST_CASE("Game shows a view what it needs to draw the run", "[game][assets]") {
    fakegl::install();
    game::GameTuning tuning = shippedTuning();
    tuning.light = game::LightTuning{.outside = 0.8F, .floor = 0.25F};
    Game game = makeGame(7, tuning);
    advance(game, 60);
    REQUIRE(game.state() == GameState::Running);

    SECTION("feet(alpha) blends from where the last step started to where it ended") {
        const math::Vec3 start = game.player().position();
        game.update(kDt, Input{.play = {.right = true}});
        const math::Vec3 end = game.player().position();
        REQUIRE(end.z < start.z);
        REQUIRE(end.x > start.x);

        CHECK(game.feet(0.0F) == start);
        CHECK(game.feet(1.0F) == end);
        CHECK(game.feet() == end); // the default is the step's end
        const math::Vec3 half = game.feet(0.5F);
        CHECK(half.x == Catch::Approx((start.x + end.x) * 0.5F).margin(1e-5));
        CHECK(half.z == Catch::Approx((start.z + end.z) * 0.5F).margin(1e-5));
    }
    SECTION("a restart leaves the feet nothing to blend from") {
        game.restart();
        CHECK(game.feet(0.0F) == game.player().position());
        CHECK(game.feet(0.0F) == game.feet(1.0F));
    }
    SECTION("the rigs' meshes are positions in kit()") {
        const std::size_t assets = game.kit().assets().size();
        REQUIRE(assets > 0);
        for (const game::AssetId id : game.runnerRig().meshes()) {
            CHECK(id < assets);
        }
        for (const game::AssetId id : game.kittenRig().meshes()) {
            CHECK(id < assets);
        }
    }
    SECTION("lightTuning() is the tuning's light, and follows applyTuning") {
        CHECK(game.lightTuning().outside == 0.8F);
        CHECK(game.lightTuning().floor == 0.25F);
        tuning.light = game::LightTuning{.outside = 0.4F, .floor = 0.1F};
        game.applyTuning(tuning);
        CHECK(game.lightTuning().outside == 0.4F);
        CHECK(game.lightTuning().floor == 0.1F);
    }
    SECTION("wholeMeters() is the distance in whole metres") {
        REQUIRE(game.distance() > 1.0F);
        CHECK(game.wholeMeters() == static_cast<int>(game.distance()));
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
        advance(game, 10, Input{.play = {.left = true, .right = true, .jump = true}});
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

    SECTION("a stray confirm mid-run is ignored") {
        press(game, Input{.menu = {.confirm = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(midRun + kDt), 1e-6));
    }
    SECTION("confirm in game over starts a fresh run") {
        game.endRun();
        advance(game, 10); // sitting on the game-over screen
        press(game, Input{.menu = {.confirm = true}});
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

// ------------------------------------------------------------------ M2.3: the track
TEST_CASE("Game runs the player down the track at the curve's speed and keeps the floor under it",
          "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    const game::DifficultyTuning curve{};
    STATIC_CHECK(game::DifficultyTuning{}.baseSpeed > 0.0F);

    advance(game, 120); // two seconds at 60 Hz: at least 2 * base, a little more as speed rises
    CHECK(game.player().z() <= -2.0F * curve.baseSpeed);
    CHECK(game.player().z() > -2.0F * curve.maxSpeed);
    CHECK(game.track().chunkAt(game.player().z()) != nullptr);
    CHECK(game.track().chunkAt(game.player().z() + Game::kCameraBack) != nullptr); // the camera too
    // The camera moved with the player.
    CHECK_THAT(game.camera().position.z,
               Catch::Matchers::WithinAbs(
                   static_cast<double>(game.player().z() + Game::kCameraBack), 1e-4));

    SECTION("game over stops the run; restart starts over on a fresh track") {
        game.endRun();
        const float frozenZ = game.player().z();
        advance(game, 60);
        CHECK(game.player().z() == frozenZ);

        press(game, Input{.menu = {.confirm = true}});
        CHECK(game.player().z() <= 0.0F);
        CHECK(game.player().z() > -1.0F);
        CHECK(backZ(game.track()) == 0.0F);
        CHECK(game.track().chunkAt(0.0F) != nullptr);
    }
}

// ------------------------------------------------------------------ M2.5: generator in the game
TEST_CASE("Game fills the track from the kit pool and reseeds on restart", "[game][assets]") {
    fakegl::install();

    SECTION("every slot carries a chunk tagged kit") {
        const Game game = makeGame();
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->hasTag("kit"));
        }
        // The start phase: the slot behind the start line, the one under the player and the one
        // ahead are flat chunks tagged start (M4.10), so every run begins on floor 0 under open
        // sky and stays there for 24 m. The kit has one such chunk, so every run opens the same.
        std::set<std::string> firstNames;
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            const Game other = makeGame(seed);
            INFO("seed " << seed);
            for (const float z : {6.0F, -1.0F, -13.0F}) {
                const game::PlacedChunk* slot = other.track().chunkAt(z);
                REQUIRE(slot != nullptr);
                REQUIRE(slot->prefab != nullptr);
                CHECK(slot->prefab->exitY == 0.0F);
                CHECK(slot->prefab->hasTag(game::kStartTag));
                CHECK(slot->baseY == 0.0F);
            }
            CHECK(other.player().y() == 0.0F);
            CHECK(other.track().floorAt(-23.9F) == 0.0F);
            const game::PlacedChunk* first = other.track().chunkAt(-1.0F);
            REQUIRE(first != nullptr);
            REQUIRE(first->prefab != nullptr);
            firstNames.insert(first->prefab->name);
        }
        CHECK(firstNames == std::set<std::string>{"entrance"});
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
        // 4321 differs somewhere in the first 300 m (nine kit chunks, 30+ picks).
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
        press(game, Input{.menu = {.confirm = true}});
        // Run k of a session uses seed + k: a pure function of the first seed, independent of
        // how far the previous run got, so a whole session replays from one number.
        CHECK(game.seed() == first + 1);
        CHECK(backZ(game.track()) == 0.0F);
        for (const game::PlacedChunk& ch : game.track().chunks()) {
            CHECK(ch.prefab != nullptr);
        }
        // Deterministic: a second game from the same first seed restarts to the same second seed
        // even though it never ran, and lays out the same track.
        Game twin = makeGame(first);
        twin.endRun();
        press(twin, Input{.menu = {.confirm = true}});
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
namespace {

// The first seed in [1, 200) whose fourth slot (world z in [-36, -24), the first pick after the
// flat start) is `name`, so a scenario against that chunk's layout is deterministic and its
// floor heights are the chunk's own.
std::optional<std::uint32_t> seedWithFourthSlot(std::string_view name) {
    for (std::uint32_t seed = 1; seed < 200; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::PlacedChunk*> slots;
        for (const game::PlacedChunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::PlacedChunk* a, const game::PlacedChunk* b) {
            return a->zStart > b->zStart;
        });
        // at(): GCC 12 at -O2 follows the path where `slots` is empty and calls slots[3] a null
        // dereference.
        const game::PlacedChunk* fourth = slots.at(3);
        if (fourth->prefab != nullptr && fourth->prefab->name == name) {
            return seed;
        }
    }
    return std::nullopt;
}

// The live obstacle nearest the start line in `lane`, or null.
const Obstacle* firstObstacleInLane(const Game& game, int lane) {
    const Obstacle* best = nullptr;
    for (const Obstacle& o : game.obstacles().items()) {
        if (!o.live || o.lane != lane) {
            continue;
        }
        if (best == nullptr || o.position.z > best->position.z) {
            best = &o;
        }
    }
    return best;
}

// Runs passively at `dt` until the run ends or `maxFrames` pass; the frames used.
int runUntilOver(Game& game, int maxFrames, float dt = kDt) {
    int frames = 0;
    while (game.state() == GameState::Running && frames < maxFrames) {
        game.update(dt, Input{});
        ++frames;
    }
    return frames;
}

// The first seed in [1, 200) whose first lane-0 obstacle is already spawned at the start and is
// of `kind`, so a scenario can be scripted against it.
std::optional<std::uint32_t> seedWithFirstLaneZero(game::CellKind kind,
                                                   const game::GameTuning& tuning) {
    for (std::uint32_t seed = 1; seed < 200; ++seed) {
        const Game probe = makeGame(seed, tuning);
        const Obstacle* first = firstObstacleInLane(probe, 0);
        if (first != nullptr && probe.obstacles().specOf(*first).cellKind == kind) {
            return seed;
        }
    }
    return std::nullopt;
}

} // namespace

TEST_CASE("Running straight ends the run on the first obstacle in the lane", "[game][assets]") {
    fakegl::install();
    // Nothing spawns inside the opening; past it, patterns come at the curve's density and two
    // thirds of the single pieces land in lane 0, so a passive run ends well within a minute.
    for (const std::uint32_t seed : {1U, 7U, 1234U, 99999U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        for (const Obstacle& o : game.obstacles().items()) {
            if (o.live) {
                CHECK(o.position.z <= -game::SpawnTuning{}.openingMeters);
            }
        }
        (void)runUntilOver(game, 60 * 60);
        REQUIRE(game.state() == GameState::GameOver);
        CHECK(game.player().z() < -game::SpawnTuning{}.openingMeters);
        // What it hit is a live obstacle covering lane 0, and nothing covering lane 0 stands
        // before it: the run ended on the first one.
        const Obstacle* hit = game.obstacles().hit(game.player().box());
        REQUIRE(hit != nullptr);
        CHECK(hit == firstObstacleInLane(game, 0));
        CHECK(hit->position.z < game.player().z() + 1.0F);
        // The run time and position freeze on game over.
        const float z = game.player().z();
        const float t = game.runTime();
        advance(game, 60);
        CHECK(game.player().z() == z);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("The first obstacle in the lane: jump a hop or a hurdle, sidestep a Dodge kind",
          "[game][assets]") {
    fakegl::install();
    const game::PlayerTuning tuning{};
    const game::GameTuning shipped = shippedTuning();

    SECTION("a jump timed so that the piece passes under the apex clears it") {
        // M3.12: a run opens on hops, so the shipped set has one waiting at the start. A hurdle
        // is at home 0.4 up the ramp; a set of one `.J.` pattern puts one at the start line.
        const bool hurdle = GENERATE(false, true);
        const game::CellKind kind = hurdle ? game::CellKind::Hurdle : game::CellKind::Hop;
        game::GameTuning run = shipped;
        if (hurdle) {
            game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
            REQUIRE(game::parsePatternRow(".J.", single.rows[0]));
            run.spawn.patterns = game::PatternSet{};
            run.spawn.patterns.items[0] = single;
            run.spawn.patterns.count = 1;
        }
        const std::optional<std::uint32_t> found = seedWithFirstLaneZero(kind, run);
        REQUIRE(found.has_value());
        Game game = makeGame(found.value_or(0), run);
        const Obstacle target = *firstObstacleInLane(game, 0);
        INFO("seed " << found.value_or(0) << ", " << game.obstacles().specOf(target).asset->name
                     << " at z " << target.position.z);
        CHECK(game.obstacles().specOf(target).cellKind == kind);
        CHECK(game.obstacles().specOf(target).asset->boundsMax.y <= tuning.maxJumpTop());
        CHECK((game.obstacles().specOf(target).asset->boundsMax.y <=
               game::ObstacleField::kHopMaxTop) == !hurdle);
        // Take off when the box's center is half a jump ahead: mid-jump over the obstacle.
        const float center = 0.5F * (target.box.min.z + target.box.max.z);
        while (game.player().z() - center > 0.5F * game.speed() * tuning.jumpDuration) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.play = {.jump = true}});
        REQUIRE(game.player().state() == PlayerState::Airborne);
        while (game.player().z() > target.box.min.z - 1.0F) {
            game.update(kDt, Input{});
            INFO("z " << game.player().z() << " y " << game.player().y());
            REQUIRE(game.state() == GameState::Running);
        }
        CHECK(game.state() == GameState::Running);
        CHECK(game.player().lane() == 0);
    }
    SECTION("a step into the open lane passes a Dodge kind, which no jump could") {
        const std::optional<std::uint32_t> found =
            seedWithFirstLaneZero(game::CellKind::Dodge, shipped);
        REQUIRE(found.has_value());
        Game game = makeGame(found.value_or(0), shipped);
        const Obstacle target = *firstObstacleInLane(game, 0);
        INFO("seed " << found.value_or(0) << ", " << game.obstacles().specOf(target).asset->name
                     << " at z " << target.position.z);
        CHECK(game.obstacles().specOf(target).asset->boundsMax.y > tuning.maxJumpTop());
        // The pattern leaves its anchor lane open: a lane that is Free at the piece's cell and
        // the three before it (the other pieces of a pattern are at most three cells apart).
        const game::PlacedChunk* slot = game.track().chunkAt(target.position.z);
        REQUIRE(slot != nullptr);
        const game::LaneOccupancy grid = game.obstacles().occupancyOf(*slot);
        int open = 0;
        for (const int lane : {-1, 1}) {
            bool free = true;
            for (std::size_t m = target.cell > 3 ? target.cell - 3 : 0; m <= target.cell; ++m) {
                free = free && grid.at(lane, m) == game::CellKind::Free;
            }
            if (free) {
                open = lane;
            }
        }
        REQUIRE(open != 0);
        while (game.player().z() > target.box.max.z + 4.0F) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.play = {.left = open < 0, .right = open > 0}});
        while (game.player().z() > target.box.min.z - 1.0F) {
            game.update(kDt, Input{});
            INFO("z " << game.player().z() << " x " << game.player().x());
            REQUIRE(game.state() == GameState::Running);
        }
        CHECK(game.player().lane() == open);
    }
}

TEST_CASE("stairs: the player climbs the ramp, the camera rides the floor, obstacles sit on top",
          "[game][assets]") {
    fakegl::install();
    const std::optional<std::uint32_t> found = seedWithFourthSlot("stairs");
    REQUIRE(found.has_value());
    const std::uint32_t seed = found.value_or(0);

    // stairs in the fourth slot: flat until z = -28, a 1 m rise over [-30, -28], then the upper
    // floor to the far edge at z = -36. Chunks carry no obstacles (M3.6) but the spawner may
    // put one past the opening at z = -30, so every section runs in ghost mode: these test the
    // floor, not collisions.
    SECTION("passive run: grounded y equals the floor every frame, up and over the top") {
        Game game = makeGame(seed);
        game.setGhost(true);
        arrive(game); // the camera has left the menu's shot (M4.17e): it is the chase camera
        bool onFloor = true;
        bool cameraOnFloor = true;
        bool sawSlope = false;
        int frames = 0;
        while (game.player().z() > -35.5F && frames < 600) {
            game.update(kDt, Input{});
            ++frames;
            const float floor = game.track().floorAt(game.player().z());
            onFloor = onFloor && std::fabs(game.player().y() - floor) < 1e-5F;
            cameraOnFloor =
                cameraOnFloor &&
                std::fabs(game.camera().position.y - (floor + Game::kCameraHeight)) < 1e-5F &&
                std::fabs(game.camera().target.y - (floor + Game::kLookAtHeight)) < 1e-5F;
            sawSlope = sawSlope || (floor > 0.1F && floor < 0.9F);
        }
        CHECK(onFloor);
        CHECK(cameraOnFloor);
        CHECK(sawSlope);
        CHECK(game.state() == GameState::Running);
        CHECK(game.player().y() == 1.0F); // standing on the upper floor near the far edge
    }
    SECTION("the kitten stands on the floor under its own z, not the player's, on the ramp") {
        // Half way up the ramp the kitten, 0.3 m behind, is 15 cm lower than the player.
        Game game = makeGame(seed);
        const GameView view = makeView(game);
        game.setGhost(true);
        Renderer renderer = makeRenderer();
        while (game.player().z() > -29.0F) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.player().y() > 0.3F);
        REQUIRE(game.player().y() < 0.7F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        const float kittenZ = feet.z + KittenRig::kOffsetZ;
        const float kittenFloor = game.track().floorAt(kittenZ);
        REQUIRE(kittenFloor < feet.y - 0.1F);
        const math::Vec3 kittenFeet(feet.x + KittenRig::kOffsetX, kittenFloor, kittenZ);
        const std::vector<Draw> kitten = kittenDraws(kittenFeet);
        REQUIRE(kitten.size() == KittenRig::kPartCount);
        CHECK(findKittenHips(kitten, kittenFeet) != nullptr);
    }
    SECTION("a jump before the ramp lands on the slope and the player then walks up it") {
        Game game = makeGame(seed);
        game.setGhost(true);
        while (game.player().z() > -26.0F) {
            game.update(kDt, Input{});
        }
        game.update(kDt, Input{.play = {.jump = true}});
        REQUIRE(game.player().state() == game::PlayerState::Airborne);
        while (game.player().state() == game::PlayerState::Airborne &&
               game.state() == GameState::Running) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.state() == GameState::Running);
        const float landedZ = game.player().z();
        const float landedFloor = game.track().floorAt(landedZ);
        CHECK(landedZ < -28.0F); // on the ramp...
        CHECK(landedZ > -30.0F);
        CHECK(landedFloor > 0.3F); // ...part way up: not back at 0, not already on top
        CHECK(landedFloor < 1.0F);
        CHECK_THAT(game.player().y(),
                   Catch::Matchers::WithinAbs(static_cast<double>(landedFloor), 1e-5));
        while (game.player().z() > -31.0F) {
            game.update(kDt, Input{});
            const float floor = game.track().floorAt(game.player().z());
            CHECK_THAT(game.player().y(),
                       Catch::Matchers::WithinAbs(static_cast<double>(floor), 1e-5));
        }
        CHECK(game.player().y() == 1.0F);
        CHECK(game.state() == GameState::Running);
    }
}

// ------------------------------------------------------------------ M2.7: game over + restart
TEST_CASE("Ten restarts leak nothing and each starts a clean run", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(100);
    const GameView view = makeView(game);
    const std::uint32_t first = game.seed();

    const auto frame = [&](const Input& input) {
        g.modelMatrices.clear();
        g.drawVaos.clear();
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    };
    // Warm-up: one run into a game over and back, so every path has sized its containers; the
    // fixture's per-draw recording is sized up front since later runs may draw more meshes.
    g.modelMatrices.reserve(fakegl::kRecordingCapacity);
    g.drawVaos.reserve(fakegl::kRecordingCapacity);
    g.brightnessZoneCounts.reserve(fakegl::kRecordingCapacity);
    g.pointLightCounts.reserve(fakegl::kRecordingCapacity);
    while (game.state() == GameState::Running) {
        frame(Input{});
    }
    // The game-over screen comes once the runner sits; its keys wait for it (M4.25).
    for (int waited = 0; waited < 600 && !game.screenReady(); ++waited) {
        frame(Input{});
    }
    frame(Input{.menu = {.confirm = true}});
    REQUIRE(game.state() == GameState::Running);

    const std::size_t before = g_allocations;
    for (int run = 0; run < 10; ++run) {
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            frame(Input{.play = {.left = frames % 50 == 0, .jump = frames % 37 == 0}});
            ++frames;
        }
        if (game.state() != GameState::GameOver) {
            game.endRun(); // a run that survived a minute still has to restart cleanly
        }
        for (int waited = 0; waited < 600 && !game.screenReady(); ++waited) {
            frame(Input{}); // the fall, then the screen sliding in: all of it drawn and counted
        }
        frame(Input{.menu = {.confirm = true}});
    }
    const std::size_t allocations = g_allocations - before;

    CHECK(allocations == 0);
    CHECK(game.state() == GameState::Running);
    CHECK(game.seed() == first + 11); // the warm-up restart plus ten more
    CHECK(game.runTime() <= kDt + 1e-6F);
    CHECK(game.player().z() >= -0.5F);
    CHECK(game.player().lane() == 0);
    CHECK(game.player().y() == 0.0F);
    CHECK(backZ(game.track()) == 0.0F);
    for (const game::PlacedChunk& c : game.track().chunks()) {
        REQUIRE(c.prefab != nullptr);
        CHECK(c.prefab->hasTag("kit"));
    }
}

// ------------------------------------------------------------------ M3.5: collectibles
namespace {
// The first seed whose ghost run scores within `frames` frames: a row in the player's lane.
std::optional<std::uint32_t> seedThatScores(int frames) {
    for (std::uint32_t seed = 1; seed < 60; ++seed) {
        Game game = makeGame(seed);
        game.setGhost(true);
        for (int i = 0; i < frames; ++i) {
            game.update(kDt, Input{});
            if (game.score() > 0) {
                return seed;
            }
        }
    }
    return std::nullopt;
}
} // namespace

TEST_CASE("Collectibles: rows are spawned, drawn, collected once and scored",
          "[game][collectibles][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();

    SECTION("a fresh run has rows ahead and draws every live one at its own position") {
        Game game = makeGame(5);
        const GameView view = makeView(game);
        CHECK(game.score() == 0);
        // The nine slots were filled at startRun; the spawn is random per segment, but over
        // eight chunks ahead there is always something.
        std::size_t live = 0;
        for (const game::Collectible& c : game.collectibles().items()) {
            live += c.live ? 1 : 0;
        }
        REQUIRE(live > 0);
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        // Every live item is drawn exactly where transformOf puts it (clock 0: rest position).
        for (const game::Collectible& c : game.collectibles().items()) {
            if (!c.live) {
                continue;
            }
            const math::Vec3 at = translationOf(game.collectibles().transformOf(c));
            const bool drawn = std::ranges::any_of(g.modelMatrices, [&](const math::Mat4& m) {
                const math::Vec3 t = translationOf(m);
                return std::fabs(t.x - at.x) < 1e-5F && std::fabs(t.y - at.y) < 1e-5F &&
                       std::fabs(t.z - at.z) < 1e-5F;
            });
            CHECK(drawn);
        }
    }
    SECTION("a ghost run through a row scores once per item and pops them") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        game.setGhost(true);
        int lastScore = 0;
        int increases = 0;
        int maxJump = 0;
        bool sawPop = false;
        for (int i = 0; i < 600; ++i) {
            game.update(kDt, Input{});
            if (game.score() > lastScore) {
                ++increases;
                maxJump = std::max(maxJump, game.score() - lastScore);
                lastScore = game.score();
            }
            sawPop = sawPop || game.collectibles().popCount() > 0;
        }
        CHECK(increases >= 1);
        CHECK(maxJump <= 2 * 10); // never a double count: at most two emblems in one sub-step
        CHECK(sawPop);
        CHECK(game.score() == lastScore);
        // The score is monotonic and survives the game-over screen, and resets with the run.
        game.endRun();
        advance(game, 10);
        CHECK(game.score() == lastScore);
        press(game, Input{.menu = {.confirm = true}});
        CHECK(game.score() == 0);
    }
    SECTION("an item is never collected twice: the pool count only ever drops by what was scored") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        game.setGhost(true);
        int collected = 0;
        for (int i = 0; i < 600; ++i) {
            const int before = game.score();
            game.update(kDt, Input{});
            if (game.score() > before) {
                ++collected; // one update may take a whole row, counted as one event here
            }
        }
        CHECK(collected >= 1);
        CHECK(game.score() >= collected); // every event is worth at least a coin
    }
    SECTION("the run hud grows with the score") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        const GameView view = makeView(game);
        game.setGhost(true);
        advance(game, 600);
        REQUIRE(game.score() > 0);
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        CHECK(renderer.endFrame().uiQuads == runHudQuads(game) + speechQuads(game));
    }
}

// ------------------------------------------------------------------ M2.9: difficulty
TEST_CASE("Speed follows the difficulty curve and resets on restart", "[game][assets]") {
    fakegl::install();
    Game game = makeGame(3);
    const game::DifficultyTuning curve{};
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
    press(game, Input{.menu = {.confirm = true}});
    CHECK(game.speed() == curve.baseSpeed);
}

TEST_CASE("Ghost mode runs through obstacles and outlives a restart", "[game][assets]") {
    fakegl::install();
    constexpr std::uint32_t kSeed = 7; // a passive run dies within a minute (see above)
    Game game = makeGame(kSeed);
    const GameView view = makeView(game);
    CHECK_FALSE(game.ghost()); // off by default
    game.setGhost(true);
    CHECK(game.ghost());

    // Straight through everything: a passive run that ends within a minute without ghost mode
    // survives a minute with it and keeps going; obstacles are still spawned and drawn.
    advance(game, 60 * 60);
    CHECK(game.state() == GameState::Running);
    CHECK(game.distance() > 400.0F); // not -z: the origin is rebased every 480 m
    CHECK(game.obstacles().liveCount() > 0);

    SECTION("F1 and the overlay still work; a game over still comes from endRun") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        Renderer renderer = makeRenderer();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        const FrameStats stats = renderer.endFrame();
        CHECK(stats.submitted > 0);
        CHECK(static_cast<std::size_t>(stats.wireframes) == 1 + game.obstacles().liveCount());
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("restart keeps ghost mode: it is a session setting, not run state") {
        game.endRun();
        press(game, Input{.menu = {.confirm = true}});
        CHECK(game.ghost());
        advance(game, 60 * 60);
        CHECK(game.state() == GameState::Running);
    }
    SECTION("switching it off mid-run restores collisions") {
        game.setGhost(false);
        (void)runUntilOver(game, 60 * 120);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.obstacles().hit(game.player().box()) != nullptr);
    }
}

TEST_CASE("Sub-stepping keeps collision honest at the clamped dt", "[game][assets]") {
    fakegl::install();
    // The thinnest kit obstacle is the 0.3 m low bar; with the 0.4 m player box the overlap
    // window along z is 0.7 m, so a sub-step of kMaxStep can never leap it, while one clamped
    // frame at the speed cap moves 0.8 m and could.
    STATIC_CHECK(Game::kMaxStep < 0.3F + game::Player::kSize.z);
    STATIC_CHECK(game::DifficultyTuning{}.maxSpeed * engine::FrameTimer::kMaxDeltaSeconds >
                 0.3F + game::Player::kSize.z);

    // Passive runs at the clamped dt: each must end with the player box still inside the
    // obstacle it met, never past it.
    for (const std::uint32_t seed : {1U, 2U, 3U, 4U, 5U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        (void)runUntilOver(game, 4000, engine::FrameTimer::kMaxDeltaSeconds);
        REQUIRE(game.state() == GameState::GameOver);
        const Obstacle* hit = game.obstacles().hit(game.player().box());
        REQUIRE(hit != nullptr);
        CHECK(game.player().box().overlaps(hit->box));
        CHECK(hit == firstObstacleInLane(game, 0));
    }
}

// ------------------------------------------------------------------ cleanup: GameTuning
TEST_CASE("Game::create takes the run's tuning; the defaults are the shipped game",
          "[game][assets]") {
    fakegl::install();
    // A tuning whose run can never end: nothing to hit.
    game::GameTuning clear = shippedTuning();
    clear.difficulty.obstacleDensityStart = 0.0F;
    clear.difficulty.obstacleDensityEnd = 0.0F;

    SECTION("a default tuning is the same run as no tuning at all") {
        Game plain = makeGame(5);
        Game tuned = makeGame(5, shippedTuning());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
        advance(plain, 120);
        advance(tuned, 120);
        CHECK(tuned.distance() == plain.distance());
        CHECK(tuned.speed() == plain.speed());
        CHECK(tuned.state() == plain.state());
        CHECK(tuned.score() == plain.score());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
    }
    SECTION("density 0: no obstacle ever, and a passive run outlives a minute") {
        Game game = makeGame(7, clear);
        CHECK(game.obstacles().liveCount() == 0);
        CHECK(runUntilOver(game, 60 * 60) == 60 * 60);
        CHECK(game.state() == GameState::Running);
        CHECK(game.obstacles().liveCount() == 0);
        CHECK(game.distance() > 400.0F);
    }
    SECTION("density 1: more obstacles than the shipped curve lays, and a passive run ends") {
        game::GameTuning dense = shippedTuning();
        dense.difficulty.obstacleDensityStart = 1.0F;
        dense.difficulty.obstacleDensityEnd = 1.0F;
        Game game = makeGame(7, dense);
        const Game stock = makeGame(7);
        CHECK(game.obstacles().liveCount() > stock.obstacles().liveCount());
        (void)runUntilOver(game, 60 * 60);
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("the speed curve is the tuning's") {
        game::GameTuning slow = clear;
        slow.difficulty.baseSpeed = 3.0F;
        slow.difficulty.maxSpeed = 3.0F;
        Game game = makeGame(1, slow);
        CHECK(game.speed() == 3.0F);
        advance(game, 60); // one second
        CHECK(game.speed() == 3.0F);
        CHECK(std::fabs(game.distance() - 3.0F) < 1e-2F);
    }
    SECTION("the jump is the tuning's") {
        game::GameTuning high = clear;
        high.player.jumpHeight = 1.5F; // jump top 1.3 m: the stacks still need dodging
        Game game = makeGame(1, high);
        CHECK(game.player().tuning().jumpHeight == 1.5F);
        const float floor = game.player().y();
        game.update(kDt, Input{.play = {.jump = true}});
        float apex = 0.0F;
        for (int i = 0; i < 60 && game.player().state() == PlayerState::Airborne; ++i) {
            apex = std::max(apex, game.player().y() - floor);
            game.update(kDt, Input{});
        }
        CHECK(apex > 1.4F);
        CHECK(apex < 1.55F);
    }
    SECTION("the jump also decides what is jumpable: one that clears every obstacle is refused") {
        // At 2.5 m no kit obstacle needs dodging, so the patterns cannot be filled. create
        // prints the reason and fails instead of starting an unlosable run.
        game::GameTuning tall = shippedTuning();
        tall.player.jumpHeight = 2.5F;
        CHECK_FALSE(Game::create(platform::fs::assetRoot(), 1, tall).has_value());
    }
    SECTION("the generator rules are the tuning's: a long flat start keeps every slot level") {
        game::GameTuning flat = clear;
        flat.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        for (const std::uint32_t seed : {1U, 2U, 3U, 4U, 5U, 6U}) {
            const Game game = makeGame(seed, flat);
            INFO("seed " << seed);
            for (const game::PlacedChunk& c : game.track().chunks()) {
                REQUIRE(c.prefab != nullptr);
                CHECK(c.prefab->exitY == 0.0F);
                CHECK(c.baseY == 0.0F);
            }
        }
    }
}

TEST_CASE("Game::applyTuning takes effect mid-run: the next frame or the next restart",
          "[game][assets]") {
    fakegl::install();
    // Nothing to hit, so a run never ends on its own.
    game::GameTuning clear = shippedTuning();
    clear.difficulty.obstacleDensityStart = 0.0F;
    clear.difficulty.obstacleDensityEnd = 0.0F;

    SECTION("the defaults applied to a stock game change nothing") {
        Game plain = makeGame(5);
        Game tuned = makeGame(5);
        advance(plain, 60);
        advance(tuned, 60);
        tuned.applyTuning(shippedTuning());
        advance(plain, 120);
        advance(tuned, 120);
        CHECK(tuned.distance() == plain.distance());
        CHECK(tuned.speed() == plain.speed());
        CHECK(tuned.state() == plain.state());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
    }
    SECTION("the speed curve switches on the next frame") {
        Game game = makeGame(3);
        advance(game, 60);
        REQUIRE(game.state() == GameState::Running);
        game::GameTuning slow = clear;
        slow.difficulty.baseSpeed = 3.0F;
        slow.difficulty.maxSpeed = 3.0F;
        game.applyTuning(slow);
        const float before = game.distance();
        game.update(kDt, Input{});
        CHECK(game.speed() == 3.0F);
        CHECK_THAT(static_cast<double>(game.distance() - before),
                   Catch::Matchers::WithinAbs(3.0 * static_cast<double>(kDt), 1e-4));
    }
    SECTION("the jump and the jumpable kinds switch together, as if created that way") {
        game::GameTuning high = clear;
        high.player.jumpHeight = 2.1F; // jump top 1.9 m: the 1.8 m stacks and the kiosk turn
                                       // Jump, the 2 m banner stays a Dodge
        const Game stock = makeGame(1);
        const Game reference = makeGame(1, high);
        Game game = makeGame(1);
        game.applyTuning(high);
        CHECK(game.player().tuning().jumpHeight == 2.1F);

        const std::span<const game::ObstacleSpec> kinds = game.obstacles().specs();
        REQUIRE(kinds.size() == reference.obstacles().specs().size());
        REQUIRE(kinds.size() == stock.obstacles().specs().size());
        bool reclassified = false;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            INFO("spec " << i);
            CHECK(kinds[i].cellKind == reference.obstacles().specs()[i].cellKind);
            reclassified =
                reclassified || kinds[i].cellKind != stock.obstacles().specs()[i].cellKind;
        }
        CHECK(reclassified); // a higher jump makes at least one Dodge kind jumpable

        const float floor = game.player().y();
        game.update(kDt, Input{.play = {.jump = true}});
        float apex = 0.0F;
        for (int i = 0; i < 60 && game.player().state() == PlayerState::Airborne; ++i) {
            apex = std::max(apex, game.player().y() - floor);
            game.update(kDt, Input{});
        }
        CHECK(apex > 1.95F);
        CHECK(apex < 2.15F);
    }
    SECTION("the opening and the generator rules wait for the restart") {
        Game game = makeGame(7);
        game::GameTuning late = shippedTuning();
        late.spawn.openingMeters = 60.0F;
        late.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        game.applyTuning(late);

        // The field already laid stays as it is: something sits inside the new opening.
        const auto nearestLive = [](const Game& run) {
            float nearest = 1.0e9F;
            for (const game::Obstacle& o : run.obstacles().items()) {
                if (o.live) {
                    nearest = std::min(nearest, -o.position.z);
                }
            }
            return nearest;
        };
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
        CHECK(nearestLive(game) < 60.0F);

        game.restart();
        REQUIRE(game.obstacles().liveCount() > 0);
        CHECK(nearestLive(game) >= 60.0F);
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->exitY == 0.0F);
            CHECK(c.baseY == 0.0F);
        }
    }
    SECTION("applied on the game-over screen, everything shows in the run the restart starts") {
        Game game = makeGame(7);
        advance(game, 30);
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        game::GameTuning late = shippedTuning();
        late.difficulty.baseSpeed = 3.0F;
        late.difficulty.maxSpeed = 3.0F;
        late.spawn.openingMeters = 60.0F;
        late.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        game.applyTuning(late);
        advance(game, 10); // game over ignores the frames, as before
        CHECK(game.state() == GameState::GameOver);

        press(game, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(game.speed() == 3.0F);
        REQUIRE(game.obstacles().liveCount() > 0);
        for (const game::Obstacle& o : game.obstacles().items()) {
            if (o.live) {
                CHECK(-o.position.z >= 60.0F);
            }
        }
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->exitY == 0.0F);
        }
        advance(game, 60);
        CHECK(game.speed() == 3.0F);
    }
    SECTION("applying tuning allocates nothing") {
        Game game = makeGame();
        advance(game, 2);
        const game::GameTuning shipped = shippedTuning(); // loading is not the thing measured
        const std::size_t before = g_allocations;
        game.applyTuning(clear);
        game.applyTuning(shipped);
        CHECK(g_allocations - before == 0);
    }
}

// ------------------------------------------------------------------ M4.5: origin rebase
namespace {

// How many things of `game` lie outside the ring's span around the player: a slot, a live
// obstacle or pickup, the camera. A stored z that an origin rebase forgot ends up here.
int outsideTheRing(const Game& game) {
    const float z = game.player().z();
    const float ring = static_cast<float>(game::Track::kChunkCount) * game::ChunkPrefab::kLength;
    const float behind = z + (2.0F * game::ChunkPrefab::kLength);
    const float ahead = z - ring - game::ChunkPrefab::kLength;
    const auto outside = [&](float at) { return at > behind || at < ahead ? 1 : 0; };
    int count = 0;
    for (const game::PlacedChunk& c : game.track().chunks()) {
        count += outside(c.zStart);
    }
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live) {
            count += outside(o.position.z) + outside(o.box.min.z) + outside(o.box.max.z) +
                     outside(o.slotZEnd);
        }
    }
    for (const game::Collectible& c : game.collectibles().items()) {
        count += c.live ? outside(c.position.z) : 0;
    }
    for (const float alpha : {0.0F, 0.5F, 1.0F}) {
        const engine::Camera cam = game.camera(alpha);
        count += cam.position.z < z || cam.position.z > z + Game::kCameraBack + 1.0F ? 1 : 0;
        count += cam.target.z > z + 1.0F || cam.target.z < z - Game::kLookAhead - 1.0F ? 1 : 0;
    }
    return count;
}

// How many live obstacles share a cell, or live pickups a spot: a slot filled twice.
int stackedPairs(const Game& game) {
    int count = 0;
    const std::span<const Obstacle> obstacles = game.obstacles().items();
    for (std::size_t i = 0; i < obstacles.size(); ++i) {
        for (std::size_t j = i + 1; j < obstacles.size(); ++j) {
            count += obstacles[i].live && obstacles[j].live &&
                             obstacles[i].lane == obstacles[j].lane &&
                             obstacles[i].position.z == obstacles[j].position.z
                         ? 1
                         : 0;
        }
    }
    const std::span<const game::Collectible> items = game.collectibles().items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        for (std::size_t j = i + 1; j < items.size(); ++j) {
            count +=
                items[i].live && items[j].live && items[i].position == items[j].position ? 1 : 0;
        }
    }
    return count;
}

// Runs `game` until the step that rebases the origin: the player's z goes up instead of down.
void advanceToRebase(Game& game) {
    for (int i = 0; i < 60 * 120; ++i) {
        const float before = game.player().z();
        game.update(kDt, Input{});
        if (game.player().z() > before) {
            return;
        }
    }
    FAIL("no rebase in two minutes");
}

} // namespace

TEST_CASE("Game rebases the origin every kRebaseDistance and the run does not notice",
          "[game][rebase][assets]") {
    fakegl::install();
    STATIC_CHECK(Game::kRebaseDistance == 40.0F * game::ChunkPrefab::kLength);
    Game game = makeGame(7);
    game.setGhost(true);
    const game::DifficultyTuning curve = shippedTuning().difficulty;

    int rebases = 0;
    int distanceJumps = 0;
    int curveSteps = 0;
    int blendSweeps = 0;
    int strays = 0;
    int stacked = 0;
    int tooFar = 0;
    std::size_t allocations = 0;
    float previousZ = game.player().z();
    float previousDistance = game.distance();
    float previousSpeed = game.speed();
    int previousScore = game.score();
    int step = 0;
    while (game.distance() < 3.5F * Game::kRebaseDistance) {
        const std::size_t before = g_allocations;
        game.update(kDt, Input{});
        allocations += g_allocations - before;
        ++step;

        const float z = game.player().z();
        const float moved = game.distance() - previousDistance;
        distanceJumps += std::fabs(moved - (game.speed() * kDt)) > 1e-2F ? 1 : 0;
        curveSteps += game.speed() < previousSpeed || game.score() < previousScore ? 1 : 0;
        tooFar += z < -(Game::kRebaseDistance + 1.0F) || z > 0.0F ? 1 : 0;
        if (z > previousZ) {
            ++rebases;
            // The step went back by the shift less what it ran, and blends from one step behind.
            distanceJumps +=
                std::fabs((z - previousZ) - (Game::kRebaseDistance - moved)) > 1e-2F ? 1 : 0;
            const engine::Camera from = game.camera(0.0F);
            const engine::Camera to = game.camera(1.0F);
            blendSweeps += std::fabs((from.position.z - to.position.z) - moved) > 1e-2F ? 1 : 0;
            blendSweeps += std::fabs((from.target.z - to.target.z) - moved) > 1e-2F ? 1 : 0;
        }
        strays += outsideTheRing(game);
        if (step % 10 == 0 || z > previousZ) {
            stacked += stackedPairs(game);
        }
        previousZ = z;
        previousDistance = game.distance();
        previousSpeed = game.speed();
        previousScore = game.score();
    }
    REQUIRE(game.state() == GameState::Running);
    CHECK(rebases == 3);
    CHECK(distanceJumps == 0); // distance() grows by speed * dt through every rebase
    CHECK(curveSteps == 0);    // the speed curve and the score never step back
    CHECK(blendSweeps == 0);   // eye and target blend over one step, not over the shift
    CHECK(strays == 0);        // nothing left behind at the old coordinates
    CHECK(stacked == 0);       // no slot filled twice
    CHECK(tooFar == 0);        // the player never drifts past the shift
    CHECK(allocations == 0);

    CHECK(game.distance() > 3.0F * Game::kRebaseDistance);
    CHECK(game.player().z() > -Game::kRebaseDistance);
    CHECK(game.speed() == curve.maxSpeed); // far past the ramp, not back at its start
    CHECK(game.obstacles().liveCount() > 0);
    CHECK(game.collectibles().liveCount() > 0);
}

TEST_CASE("The step that rebases the origin draws the scene around the player",
          "[game][rebase][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);
    game.setGhost(true);
    advanceToRebase(game);
    const float z = game.player().z();
    REQUIRE(z > -1.0F);
    REQUIRE(game.distance() > Game::kRebaseDistance);

    const float ring = static_cast<float>(game::Track::kChunkCount) * game::ChunkPrefab::kLength;
    for (const float alpha : {0.0F, 0.5F, 1.0F}) {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera(alpha));
        view.render(game, renderer, alpha);
        const FrameStats stats = renderer.endFrame();
        INFO("alpha " << alpha);
        CHECK(stats.submitted > 9);

        // Column 3 is the translation: nothing is drawn 480 m away, runner and kitten included.
        int farAway = 0;
        for (const math::Mat4& model : g.modelMatrices) {
            farAway += std::fabs(model.m[14] - z) > ring + 24.0F ? 1 : 0;
        }
        CHECK(farAway == 0);
        CHECK(g.lastCameraPosition.z >= z);
        CHECK(g.lastCameraPosition.z <= z + Game::kCameraBack + 1.0F);
    }
}

TEST_CASE("A restart after a rebase starts from zero again", "[game][rebase][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true);
    advanceToRebase(game);
    advance(game, 600);
    REQUIRE(game.distance() > Game::kRebaseDistance + 100.0F);
    const float curveBase = shippedTuning().difficulty.baseSpeed;
    const auto nearestLive = [](const Game& run) {
        float nearest = 1.0e9F;
        for (const Obstacle& o : run.obstacles().items()) {
            if (o.live) {
                nearest = std::min(nearest, -o.position.z);
            }
        }
        return nearest;
    };

    SECTION("game over keeps the whole distance on the screen") {
        const float reached = game.distance();
        game.endRun();
        advance(game, 30);
        CHECK(game.distance() == reached);
        CHECK(game.distance() > -game.player().z() + Game::kRebaseDistance - 1.0F);
    }
    SECTION("restart(): distance 0, base speed, the opening kept clear, the ring at the start") {
        game.restart();
        CHECK(game.distance() == 0.0F);
        CHECK(game.player().z() == 0.0F);
        CHECK(game.speed() == curveBase);
        CHECK(backZ(game.track()) == 0.0F);
        REQUIRE(game.obstacles().liveCount() > 0);
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
        CHECK(outsideTheRing(game) == 0);

        advance(game, 60);
        CHECK(game.distance() > 0.9F * curveBase);
        CHECK(game.distance() < 1.2F * curveBase); // one second in, on the start of the ramp
        CHECK_THAT(game.distance(),
                   Catch::Matchers::WithinAbs(static_cast<double>(-game.player().z()), 1e-5));
    }
    SECTION("confirm from game over does the same") {
        game.endRun();
        press(game, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(game.distance() == 0.0F);
        CHECK(game.speed() == curveBase);
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
    }
}
