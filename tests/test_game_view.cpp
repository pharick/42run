// game::GameView, what a frame of a Game submits: the scene and the chase camera, the run hud,
// fog, the brightness zone of each slot, the point lights, the post pass and the blend between
// two steps, and that a steady-state frame allocates nothing. Also what the view loads and owns.
// Every frame goes through support/fake_gl.hpp with the real assets/ copy, and the uniforms it
// recorded are read back. The run itself is in test_game.cpp.

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/passes/texture_units.hpp"
#include "engine/render/renderer.hpp"
#include "game/game.hpp"
#include "game/play/difficulty.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/play/player.hpp"
#include "game/rig/kitten.hpp"
#include "game/rig/runner.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/view/screens.hpp"
#include "game/world/aabb.hpp"
#include "game/world/chunk.hpp"
#include "game/world/daylight.hpp"
#include "game/world/kit.hpp"
#include "game/world/sky.hpp"
#include "game/world/track.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/fake_gl.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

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
using game::RunnerRig;
using harness::advance;
using harness::arrive;
using harness::Draw;
using harness::findKittenHips;
using harness::findPart;
using harness::inked;
using harness::kConfirm;
using harness::kDt;
using harness::kEscape;
using harness::kittenDraws;
using harness::lightAt;
using harness::makeGame;
using harness::makeView;
using harness::press;
using harness::runHudQuads;
using harness::speechQuads;
using harness::started;
using harness::translationOf;

namespace {

using fakegl::g;

// The run's look as shipped: GameTuning's default, which assets/tuning.txt spells out (M4.6d).
constexpr engine::PostSettings kRunPost = game::GameTuning{}.post;

// ------------------------------------------------------------------ helpers
// The draws standing on the player's feet: every pivot in a box around the runner's body, 0.4 m
// to each side, a stride before and behind, from just above the floor to above the head. Floor
// tiles and lane obstacles sit on the floor and never qualify, and the kitten stands 0.65 m to the
// left; the fifteen rig parts always do (the lowest pivot is an ankle, 8.5 cm up).
std::vector<Draw> drawsAtFeet(math::Vec3 feet) {
    std::vector<Draw> out;
    for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
        const math::Vec3 t = translationOf(g.modelMatrices[i]);
        if (std::fabs(t.x - feet.x) < 0.4F && std::fabs(t.z - feet.z) < 0.75F &&
            t.y >= feet.y + 0.05F && t.y <= feet.y + 1.7F) {
            out.push_back({.matrix = g.modelMatrices[i], .vao = g.drawVaos[i]});
        }
    }
    return out;
}

// The runner's pelvis among `draws`: the pivot over the feet, between the lowest the run rides
// and the standing height.
const Draw* findPelvis(const std::vector<Draw>& draws, math::Vec3 feet) {
    const float lowest = RunnerRig::kRootHeight + RunnerRig::kRideHeight - RunnerRig::kBob;
    return findPart(draws, feet + math::Vec3(0.0F, lowest, 0.0F), RunnerRig::kRootHeight - lowest);
}

} // namespace

// ------------------------------------------------------------------ create
TEST_CASE("GameView::create loads the kit's meshes and the font, or nothing", "[game][assets]") {
    fakegl::install();
    const std::filesystem::path root = platform::fs::assetRoot();

    SECTION("one mesh per asset of the game's kit and the cube of the collider boxes") {
        const Game game = makeGame();
        REQUIRE(g.liveVaos.empty()); // the game itself owns none
        {
            const std::optional<GameView> view = GameView::create(root, game.kit());
            REQUIRE(view.has_value());
            CHECK(g.liveVaos.size() == game.kit().assets().size() + 1);
        }
        CHECK(g.liveVaos.empty()); // released with the view
    }
    SECTION("a root without the meshes gives no view and leaves nothing behind") {
        const Game game = makeGame();
        const CaptureStderr err;
        CHECK_FALSE(GameView::create(root / "does_not_exist", game.kit()).has_value());
        CHECK_FALSE(err.str().empty()); // the mesh loader printed the reason
        CHECK(g.liveVaos.empty());
    }
    SECTION("the font is the view's too: a root without it gives no view") {
        // An empty kit asks for no mesh, so the font is the only file read.
        const game::Kit empty;
        const TempDir dir;
        const CaptureStderr err;
        CHECK_FALSE(GameView::create(dir.path(), empty).has_value());
        CHECK(err.str().find("ui.txt") != std::string::npos);
        CHECK(GameView::create(root, empty).has_value());
    }
}

TEST_CASE("One view draws every game made from the same kit", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    const Game first = makeGame(7);
    const Game second = makeGame(31);
    const GameView view = makeView(first);
    const GameView own = makeView(second);

    const auto frame = [&](const GameView& with) {
        renderer.beginFrame(1280, 720, second.camera());
        with.render(second, renderer);
        return renderer.endFrame();
    };
    const FrameStats borrowed = frame(view);
    const FrameStats native = frame(own);
    CHECK(borrowed.submitted == native.submitted);
    CHECK(borrowed.drawCalls == native.drawCalls);
    CHECK(borrowed.vaoBinds == native.vaoBinds);
    CHECK(borrowed.uiQuads == native.uiQuads);
}

// ------------------------------------------------------------------ collider boxes
TEST_CASE("The orbit walk's wireframes are the colliders themselves", "[game][inspector][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);
    advance(game, 30);
    game.update(kDt, Input{.toggleInspect = true});
    REQUIRE(game.inspector().active());
    REQUIRE(game.obstacles().liveCount() > 0);

    // How many of the frame's draws span `box`: the unit cube's corners 0 and 1 on its two.
    // No kit mesh can: a placement only moves and turns, so its 0 and 1 stay a cube's apart.
    const auto drawsSpanning = [&](const game::Aabb& box) {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        return std::ranges::count_if(g.modelMatrices, [&](const math::Mat4& m) {
            return math::transformPoint(m, math::Vec3(0.0F, 0.0F, 0.0F)) == box.min &&
                   math::transformPoint(m, math::Vec3(1.0F, 1.0F, 1.0F)) == box.max;
        });
    };

    SECTION("one box on the player, from its least corner to its greatest") {
        CHECK(drawsSpanning(game.player().box()) == 1);
    }
    SECTION("one box on every live obstacle") {
        for (const Obstacle& obstacle : game.obstacles().items()) {
            if (obstacle.live) {
                CHECK(drawsSpanning(obstacle.box) >= 1); // two obstacles may share a box
            }
        }
    }
    SECTION("switched off, or outside the walk, no box is drawn") {
        game.update(kDt, Input{.inspect = {.toggleWireframe = true}});
        REQUIRE_FALSE(game.inspector().wireframes());
        CHECK(drawsSpanning(game.player().box()) == 0);

        game.update(kDt, Input{.inspect = {.toggleWireframe = true}});
        press(game, Input{.menu = {.resume = true}}); // Escape leaves the walk
        REQUIRE_FALSE(game.inspector().active());
        REQUIRE(game.inspector().wireframes());
        CHECK(drawsSpanning(game.player().box()) == 0);
    }
}

// ------------------------------------------------------------------ render
TEST_CASE("GameView::render submits the scene without touching state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();
    advance(game, 10);
    arrive(game); // the menu has slid out: what is drawn is the run's own
    const float before = game.runTime();

    const Game& constGame = game; // the view only reads: it must compile on a const reference
    const GameView view = makeView(constGame);
    renderer.beginFrame(1280, 720, constGame.camera());
    view.render(constGame, renderer);
    const FrameStats stats = renderer.endFrame();

    // The kit chunks' placements plus the runner's fifteen parts; every mesh switch is one VAO
    // bind.
    CHECK(stats.submitted >= 2 + 15);
    // The run hud, and Mint's corner while the run's first line is up (M4.18c).
    CHECK(stats.uiQuads == runHudQuads(constGame) + speechQuads(constGame));
    // One draw per item, and a second one for each mesh with a blended tail (M4.12): the run
    // opens in the entrance chunk, behind glass walls.
    CHECK(stats.blendedDraws > 0);
    CHECK(stats.drawCalls == stats.submitted + stats.blendedDraws + stats.uiQuads);
    CHECK(stats.vaoBinds >= 9 + 2); // the runner's nine meshes, two tiles
    CHECK(stats.vaoBinds <= stats.drawCalls);
    CHECK(g.drawCalls == stats.drawCalls);
    CHECK(game.runTime() == before);
    CHECK(game.state() == GameState::Running);

    SECTION("fifteen draws are the runner, hung from the player's feet") {
        // The renderer sorts draws by mesh, so the parts are found by where they stand: the
        // pelvis pivot is the hips, at the player's x and z, kRootHeight above the feet less
        // what the run rides low by; the other fourteen hang from it, socket by socket
        // (test_runner walks that tree).
        const math::Vec3 feet = game.player().position();
        // One upload per mesh draw. The run hud's quads come last and carry no model matrix,
        // so the two recordings still line up index by index.
        REQUIRE(g.modelMatrices.size() + static_cast<std::size_t>(stats.uiQuads) ==
                g.drawVaos.size());
        const std::vector<Draw> parts = drawsAtFeet(feet);
        REQUIRE(parts.size() == RunnerRig::kPartCount);
        const Draw* pelvis = findPelvis(parts, feet);
        REQUIRE(pelvis != nullptr);
        const math::Vec3 hips = translationOf(pelvis->matrix);
        CHECK(hips.y < feet.y + RunnerRig::kRootHeight); // ten frames in, the run is on

        // Facing -z: the model's +x axis is mirrored, and its +z axis points down the track,
        // tipped by the run's forward lean.
        CHECK_THAT(pelvis->matrix.at(0, 0), Catch::Matchers::WithinAbs(-1.0, 1e-5));
        CHECK(pelvis->matrix.at(2, 2) < -0.9F);

        // The thighs hang from the hips, which the lean turns about and does not move (the
        // turn mirrors x).
        const Draw* legL = findPart(parts, hips + math::Vec3(0.1F, 0.0F, 0.0F));
        const Draw* legR = findPart(parts, hips + math::Vec3(-0.1F, 0.0F, 0.0F));
        REQUIRE(legL != nullptr);
        REQUIRE(legR != nullptr);

        // Nine meshes for fifteen parts: the pelvis, the chest and the head once, and the six
        // limb meshes twice each, left and right.
        CHECK(legL->vao == legR->vao);
        std::map<GLuint, int> uses;
        for (const Draw& d : parts) {
            ++uses[d.vao];
        }
        CHECK(uses.size() == 9);
        CHECK(uses[pelvis->vao] == 1);
        CHECK(uses[legL->vao] == 2);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 1; }) == 3);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 2; }) == 6);
    }
    SECTION("the runner follows the player into the right lane and up into a jump") {
        game.update(kDt, Input{.play = {.right = true, .jump = true}});
        advance(game, 10);
        REQUIRE(game.player().x() > 0.1F);
        REQUIRE(game.player().y() > game.track().floorAt(game.player().z()) + 0.1F);
        REQUIRE(game.player().state() == PlayerState::Airborne);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        const std::vector<Draw> parts = drawsAtFeet(feet);
        // In the lane and up in the air, not on the floor at x = 0.
        CHECK(parts.size() == RunnerRig::kPartCount);
        CHECK(findPelvis(parts, feet) != nullptr);
    }
    SECTION("a lane change leans the runner into it, and the lean is gone once it arrives") {
        // M4.15c, the game's side of it: the sideways speed reaches the rig with the right
        // sign. The head's pivot is the highest of the fifteen; its x against the pelvis' is
        // the lean. The runner's nine meshes are told from a coin in the lane by their VAOs,
        // taken from the first frame, where nothing else is near.
        std::set<GLuint> runnerVaos;
        const auto headAgainstHips = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            std::vector<Draw> parts = drawsAtFeet(feet);
            if (runnerVaos.empty()) {
                REQUIRE(parts.size() == RunnerRig::kPartCount);
                for (const Draw& d : parts) {
                    runnerVaos.insert(d.vao);
                }
            }
            std::erase_if(parts, [&](const Draw& d) { return !runnerVaos.contains(d.vao); });
            REQUIRE(parts.size() == RunnerRig::kPartCount);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            math::Vec3 top(0.0F, -1.0e9F, 0.0F);
            for (const Draw& d : parts) {
                const math::Vec3 t = translationOf(d.matrix);
                if (t.y > top.y) {
                    top = t;
                }
            }
            return top.x - translationOf(pelvis->matrix).x;
        };
        // Running straight the neck sways a centimetre or two with the chest's twist. The full
        // lean carries it twelve.
        const float sway = 0.025F;
        CHECK(std::fabs(headAgainstHips()) < sway);
        game.update(kDt, Input{.play = {.right = true}});
        advance(game, 5);
        REQUIRE(game.player().x() > 0.5F);
        CHECK(headAgainstHips() > 2.0F * sway); // toward +x, the way it is going
        advance(game, 45);                      // three quarters of a second: arrived, settled
        CHECK(std::fabs(headAgainstHips()) < sway);
        game.update(kDt, Input{.play = {.left = true}});
        advance(game, 5);
        CHECK(headAgainstHips() < -2.0F * sway);
    }
    SECTION("the runner tucks its legs at the top of a jump and stands on them again after") {
        // The lowest pivot of the fifteen is an ankle: kAnkleHeight over the feet point while
        // that foot is planted, and well over it in the tuck.
        const auto lowestOverFeet = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            REQUIRE(parts.size() >= RunnerRig::kPartCount);
            float lowest = 1.0e9F;
            for (const Draw& d : parts) {
                lowest = std::min(lowest, translationOf(d.matrix).y - feet.y);
            }
            return lowest;
        };
        game.update(kDt, Input{.play = {.jump = true}});
        // Every loop of this flight is bounded: a broken integrator must fail, not hang.
        int frames = 0;
        while (game.player().verticalSpeed() > 0.0F) { // to the apex
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        CHECK(lowestOverFeet() > RunnerRig::kAnkleHeight + 0.08F);
        // Coming down, the legs reach forward for the ground: an ankle is ahead of the hips.
        // Pushing off they trail behind them, so this tells the two ends of the jump apart.
        const float takeoff = game.player().tuning().takeoffSpeed();
        while (game.player().verticalSpeed() > -0.8F * takeoff) {
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            float ahead = 0.0F; // of the feet point, which is under the hips; -z is ahead
            for (const Draw& d : drawsAtFeet(feet)) {
                const math::Vec3 t = translationOf(d.matrix);
                if (t.y - feet.y < 0.2F) { // an ankle
                    ahead = std::max(ahead, feet.z - t.z);
                }
            }
            CHECK(ahead > 0.05F);
        }
        while (game.player().state() == PlayerState::Airborne) {
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        // Back in the run a foot is planted for a few frames of every step: over a third of a
        // second the lowest ankle seen is a planted one.
        advance(game, 15);
        float planted = 1.0e9F;
        for (int i = 0; i < 20; ++i) {
            advance(game, 1);
            planted = std::min(planted, lowestOverFeet());
        }
        CHECK(planted < RunnerRig::kAnkleHeight + 0.01F);
        CHECK(planted > RunnerRig::kAnkleHeight - 0.01F);
    }
    SECTION("eighteen draws are the kitten: left of the player, a step behind, on the floor") {
        // A second into the run it is back from her feet, where it sat on the menu (M4.17e),
        // to its place beside her. Ghost: nothing the track laid matters here.
        game.setGhost(true);
        advance(game, 60);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        const math::Vec3 kittenFeet(feet.x + KittenRig::kOffsetX, feet.y,
                                    feet.z + KittenRig::kOffsetZ);
        const std::vector<Draw> kitten = kittenDraws(kittenFeet);
        REQUIRE(kitten.size() == KittenRig::kPartCount);
        const Draw* hips = findKittenHips(kitten, kittenFeet);
        REQUIRE(hips != nullptr);
        // Ten frames in it gallops: the hip joints ride lower than they stand, which is just
        // over a centimetre under the height of straight legs.
        CHECK(translationOf(hips->matrix).y < kittenFeet.y + KittenRig::kRootHeight - 0.018F);
        // Facing -z like the runner: the model's +x is mirrored, and its +z points down the
        // track, tipped by the spine's pitch.
        CHECK_THAT(hips->matrix.at(0, 0), Catch::Matchers::WithinAbs(-1.0, 1e-5));
        CHECK(hips->matrix.at(2, 2) < -0.9F);
        // Twelve meshes for eighteen parts: the six leg meshes twice each, left and right.
        std::map<GLuint, int> uses;
        for (const Draw& d : kitten) {
            ++uses[d.vao];
        }
        CHECK(uses.size() == 12);
        CHECK(uses[hips->vao] == 1);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 1; }) == 6);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 2; }) == 6);
        // The head is ahead of the hips and the tail behind them: the highest pivots at each end.
        float ahead = 0.0F;
        float behind = 0.0F;
        for (const Draw& d : kitten) {
            const math::Vec3 t = translationOf(d.matrix);
            ahead = std::max(ahead, kittenFeet.z - t.z);
            behind = std::max(behind, t.z - kittenFeet.z);
        }
        CHECK(ahead > 0.15F);
        CHECK(behind > 0.05F);
        // Nothing of the kitten stands in the runner's footprint.
        CHECK(drawsAtFeet(feet).size() == RunnerRig::kPartCount);
    }
    SECTION("the kitten arrives in the new lane after the player, and snaps there on a restart") {
        for (int i = 0; i < 6; ++i) { // 0.1 s of moving right
            game.update(kDt, Input{.play = {.right = true}});
        }
        const float playerX = game.player().x();
        REQUIRE(playerX > 0.5F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        // The hips are the only draw at the kitten's own z, at the height of its hip joints,
        // within 1.5 m to the player's left: it is turned into the lane change, which swings
        // every other pivot off that line...
        const float lowest = KittenRig::kRootHeight + KittenRig::kRideHeight - KittenRig::kBob;
        int bodies = 0;
        float kittenX = 0.0F;
        for (const math::Mat4& m : g.modelMatrices) {
            const math::Vec3 t = translationOf(m);
            if (std::fabs(t.z - (feet.z + KittenRig::kOffsetZ)) < 1e-4F && t.x < feet.x &&
                t.x > feet.x - 1.5F && t.y >= feet.y + lowest - 1e-4F &&
                t.y <= feet.y + KittenRig::kRootHeight + 1e-4F) {
                ++bodies;
                kittenX = t.x;
            }
        }
        REQUIRE(bodies == 1);
        // ...and it trails the lane change: still left of where it will settle.
        CHECK(kittenX < playerX + KittenRig::kOffsetX - 0.05F);
        CHECK(kittenX > KittenRig::kOffsetX); // but it has started moving

        game.endRun();
        press(game, Input{.menu = {.confirm = true}}); // startRun: the player is back in lane 0...
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const math::Vec3 newFeet = game.player().position();
        const math::Vec3 newKitten(newFeet.x + KittenRig::kOffsetX, newFeet.y,
                                   newFeet.z + KittenRig::kOffsetZ);
        // ...and so is the kitten, standing square: all eighteen parts around its spot.
        const std::vector<Draw> kitten = kittenDraws(newKitten);
        CHECK(kitten.size() == KittenRig::kPartCount);
        CHECK(findKittenHips(kitten, newKitten) != nullptr);
    }
    SECTION("the kitten sits down behind a screen and is on its feet for the next run") {
        // M4.16d, the game's side of it: game over and the menu tell the rig to sit. Seated, the
        // hip joints are 9 cm over the floor; standing, about 21.
        const auto hipsOverFloor = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const float kittenX = feet.x + KittenRig::kOffsetX;
            const float kittenZ = feet.z + KittenRig::kOffsetZ;
            float height = -1.0F;
            int found = 0;
            for (const math::Mat4& m : g.modelMatrices) {
                const math::Vec3 t = translationOf(m);
                // The hips and the tail's root are the only pivots on the kitten's own line;
                // the hips are the lower of the two.
                if (std::fabs(t.x - kittenX) < 1e-3F && std::fabs(t.z - kittenZ) < 1e-3F &&
                    t.y > feet.y + 0.02F && t.y < feet.y + 0.3F) {
                    height = found == 0 ? t.y - feet.y : std::min(height, t.y - feet.y);
                    ++found;
                }
            }
            REQUIRE(found >= 1);
            return height;
        };
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        for (int i = 0; i < 45; ++i) { // three quarters of a second on the game-over screen
            game.update(kDt, Input{});
        }
        CHECK_THAT(hipsOverFloor(), Catch::Matchers::WithinAbs(0.09, 0.01));

        press(game, Input{.menu = {.confirm = true}}); // a retry: a fresh run
        REQUIRE(game.state() == GameState::Running);
        CHECK(hipsOverFloor() > 0.19F); // the new run's kitten starts on its feet
        advance(game, 30);
        CHECK(hipsOverFloor() > 0.16F); // up and running
    }
    SECTION("the legs stride while running and hang straight after a restart") {
        // Ten frames at 8 m/s are well into the stride: the two thighs are turned, each its
        // own way. A restart stands the runner up again.
        const auto legs = [&]() {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            const math::Vec3 hips = translationOf(pelvis->matrix);
            const Draw* legL = findPart(parts, hips + math::Vec3(0.1F, 0.0F, 0.0F));
            const Draw* legR = findPart(parts, hips + math::Vec3(-0.1F, 0.0F, 0.0F));
            REQUIRE(legL != nullptr);
            REQUIRE(legR != nullptr);
            return std::tuple{legL->matrix, legR->matrix, hips.y - feet.y};
        };
        // Row 2 of the y column: how far the thigh's own up axis tips along the track.
        const auto [leftRun, rightRun, hipsRun] = legs();
        CHECK(std::fabs(leftRun.at(2, 1)) > 0.01F);
        CHECK(std::fabs(rightRun.at(2, 1)) > 0.01F);
        CHECK(std::fabs(leftRun.at(2, 1) - rightRun.at(2, 1)) > 0.05F); // not side by side
        CHECK(hipsRun < RunnerRig::kRootHeight);                        // riding low

        game.endRun();
        press(game, Input{.menu = {.confirm = true}}); // startRun resets the rig
        const auto [leftNew, rightNew, hipsNew] = legs();
        CHECK(std::fabs(leftNew.at(2, 1)) < 1e-6F); // standing: vertical
        CHECK(std::fabs(rightNew.at(2, 1)) < 1e-6F);
        CHECK_THAT(hipsNew,
                   Catch::Matchers::WithinAbs(static_cast<double>(RunnerRig::kRootHeight), 1e-5));
    }
    SECTION("a crash seats the runner behind where it hit, breathing, until the next run") {
        // M4.15e, the game's side of it: on the game-over screen the rig is told it crashed and
        // is stepped on. The runner's fifteen draws are told from everything else by their
        // VAOs, taken from this frame, where nothing else stands in the box at its feet; the
        // pelvis and the head are the hips' pivot and the highest one.
        std::set<GLuint> runnerVaos;
        GLuint pelvisVao = 0;
        GLuint headVao = 0;
        {
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            REQUIRE(parts.size() == RunnerRig::kPartCount);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            pelvisVao = pelvis->vao;
            float top = -1.0e9F;
            for (const Draw& d : parts) {
                runnerVaos.insert(d.vao);
                if (translationOf(d.matrix).y > top) {
                    top = translationOf(d.matrix).y;
                    headVao = d.vao;
                }
            }
        }
        struct Seen {
            math::Vec3 hips;
            math::Mat4 head;
            float lowest{1.0e9F}; // the lowest pivot over the floor: an ankle or a wrist
            std::size_t parts{0};
        };
        const auto look = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            Seen seen;
            for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
                if (!runnerVaos.contains(g.drawVaos[i])) {
                    continue;
                }
                ++seen.parts;
                const math::Vec3 t = translationOf(g.modelMatrices[i]);
                seen.lowest = std::min(seen.lowest, t.y - feet.y);
                if (g.drawVaos[i] == pelvisVao) {
                    seen.hips = t - feet;
                } else if (g.drawVaos[i] == headVao) {
                    seen.head = g.modelMatrices[i];
                }
            }
            REQUIRE(seen.parts == RunnerRig::kPartCount);
            return seen;
        };
        const Seen running = look();
        CHECK_THAT(running.hips.z, Catch::Matchers::WithinAbs(0.0, 1e-5)); // over its feet

        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        const math::Vec3 where = game.player().position();
        const float time = game.runTime();
        advance(game, 6); // a tenth of a second: hit, and going back
        const Seen hit = look();
        CHECK(hit.hips.z > 0.02F);
        CHECK(hit.hips.y > 0.5F); // still up
        advance(game, 84);        // a second and a half in all: down
        const Seen seated = look();
        CHECK_THAT(seated.hips.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(RunnerRig::kFallShift), 1e-4));
        CHECK(seated.hips.y < 0.25F);
        CHECK(seated.hips.y > RunnerRig::kSeatDepth - 1e-4F);
        CHECK(seated.lowest > 0.05F); // nothing through the floor: the lowest pivot is an ankle
        CHECK_THAT(seated.hips.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        // The run itself has stopped where it was: the fall is the rig's, not the player's.
        CHECK(game.player().position() == where);
        CHECK(game.runTime() == time);

        // And it goes on: ten seconds later the hips have not moved and the head has, and a
        // quarter of a second after that it has moved again.
        advance(game, 600);
        const Seen later = look();
        CHECK(later.hips == seated.hips);
        CHECK(!(later.head == seated.head));
        advance(game, 15);
        const Seen breath = look();
        CHECK(breath.hips == seated.hips);
        CHECK(!(breath.head == later.head));
        CHECK(std::fabs(translationOf(breath.head).y - translationOf(later.head).y) < 0.05F);

        // The next run stands up at once.
        press(game, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        const Seen again = look();
        CHECK_THAT(again.hips.z, Catch::Matchers::WithinAbs(0.0, 1e-6));
        CHECK_THAT(again.hips.y,
                   Catch::Matchers::WithinAbs(static_cast<double>(RunnerRig::kRootHeight), 1e-5));
    }
    SECTION("a crash in the air comes down before it sits") {
        // The pelvis among the draws, by its VAO, from the frame above: the hips' pivot.
        const math::Vec3 start = game.player().position();
        const std::vector<Draw> standing = drawsAtFeet(start);
        const Draw* pelvis = findPelvis(standing, start);
        REQUIRE(pelvis != nullptr);
        const GLuint pelvisVao = pelvis->vao;

        game.update(kDt, Input{.play = {.jump = true}});
        int rising = 0;
        while (game.player().verticalSpeed() > 0.3F * game.player().tuning().takeoffSpeed()) {
            advance(game, 1);        // well off the ground and still rising
            REQUIRE(++rising < 600); // never slows: fail, do not hang
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        const math::Vec3 where = game.player().position();
        const float floor = game.track().floorAt(where.z);
        REQUIRE(where.y > floor + 0.5F);
        game.endRun();

        float highest = where.y;
        int frames = 0;
        while (game.player().state() == PlayerState::Airborne && frames < 600) {
            advance(game, 1);
            ++frames;
            highest = std::max(highest, game.player().y());
        }
        // Down within the time a jump takes, never higher than where it was hit, and nowhere
        // but straight down.
        CHECK(frames < 40);
        CHECK(frames > 5);
        CHECK(highest == where.y);
        CHECK(game.player().y() == floor);
        CHECK(game.player().x() == where.x);
        CHECK(game.player().z() == where.z);

        // The rig is told the runner is in the air, so the fall's clock waits at the recoil
        // until the touchdown: the flight is longer than kRecoilTime, and without the wait the
        // runner would be seated the moment it lands. The seat comes kSeatTime - kRecoilTime
        // after the touchdown: 8 frames on the hips are still coming down, 6 more and they rest.
        REQUIRE(static_cast<float>(frames) * kDt > RunnerRig::kRecoilTime);
        const auto hipsOverFloor = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
            float up = -1.0F;
            for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
                if (g.drawVaos[i] == pelvisVao) {
                    up = translationOf(g.modelMatrices[i]).y - floor;
                }
            }
            REQUIRE(up > 0.0F); // the pelvis was drawn
            return up;
        };
        advance(game, 8);
        const float comingDown = hipsOverFloor();
        advance(game, 6);
        const float resting = hipsOverFloor();
        CHECK(comingDown > 0.28F);
        CHECK(comingDown > resting + 0.05F);
        CHECK(resting < 0.25F);

        // The blend follows it down: half way through a step the feet are between the two.
        game.endRun(); // idempotent: still one game over
        REQUIRE(game.state() == GameState::GameOver);
        advance(game, 90);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        // Seated on the floor: the lowest pivot near the runner is an ankle on it, and no
        // pivot of the fifteen is left up where the jump was.
        float lowest = 1.0e9F;
        std::size_t nearby = 0;
        for (const math::Mat4& m : g.modelMatrices) {
            const math::Vec3 t = translationOf(m);
            if (std::fabs(t.x - where.x) < 0.4F && t.z > where.z - 0.3F && t.z < where.z + 1.2F &&
                t.y > floor + 0.05F && t.y < floor + 1.0F) {
                lowest = std::min(lowest, t.y - floor);
                ++nearby;
            }
        }
        CHECK(nearby >= RunnerRig::kPartCount);
        CHECK_THAT(lowest,
                   Catch::Matchers::WithinAbs(static_cast<double>(RunnerRig::kAnkleHeight), 2e-3));
    }
    SECTION("the same again on the game-over screen") {
        game.endRun();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        CHECK(renderer.endFrame().submitted == stats.submitted);
    }
}

TEST_CASE("Game::camera is the runner camera from PLAN.md", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    advance(game, 1); // the camera is placed in update
    arrive(game);     // and has left the menu's shot (M4.17e), which test_game_menu.cpp looks at

    // (0, floor + 2.5, z + kCameraBack) looking at (0, floor + 1.1, z - 8): behind and above, down
    // the track, and it does not sway with the player's x. 4.5 m back keeps the feet, the kitten at
    // z + 0.3 and the outer lanes inside a 50-degree frame (M3.4). The camera rides the floor
    // under the player, which is 0 for the first 24 m: the generator's first three picks are flat.
    const auto expectCamera = [&](float z) {
        const engine::Camera& cam = game.camera();
        const auto floor = static_cast<double>(game.track().floorAt(z));
        CHECK_THAT(cam.position.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.position.y, Catch::Matchers::WithinAbs(floor + 2.5, 1e-5));
        CHECK_THAT(cam.position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(z + Game::kCameraBack), 1e-4));
        CHECK_THAT(cam.target.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.target.y, Catch::Matchers::WithinAbs(floor + 1.1, 1e-5));
        CHECK_THAT(cam.target.z, Catch::Matchers::WithinAbs(static_cast<double>(z) - 8.0, 1e-4));
        CHECK(cam.up == math::Vec3(0.0F, 1.0F, 0.0F));
        // The player stands in front of the camera (view-space -Z).
        const math::Vec3 playerInView = math::transformPoint(cam.view(), game.player().position());
        CHECK(playerInView.z < 0.0F);
    };

    SECTION("at the start of a run") {
        CHECK(game.track().floorAt(game.player().position().z) == 0.0F);
        expectCamera(game.player().position().z);
    }
    SECTION("stays centred while the player is in the right lane") {
        game.update(kDt, Input{.play = {.right = true}});
        advance(game, 120);
        REQUIRE(game.player().lane() == 1);
        expectCamera(game.player().position().z);
    }
    SECTION("freezes on game over") {
        game.endRun();
        const engine::Camera frozen = game.camera();
        advance(game, 30, Input{.play = {.left = true, .jump = true}});
        CHECK(game.camera().position == frozen.position);
        CHECK(game.camera().target == frozen.target);
    }
}

TEST_CASE("A steady-state frame allocates nothing", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();
    const GameView view = makeView(game);

    const auto frame = [&] {
        g.modelMatrices.clear();
        g.drawVaos.clear(); // the fixture's own recording must not grow either
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, Input{});
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    };

    // Warm up: first-frame growth of the draw list and the uniform-location cache is allowed.
    // The fixture's own per-draw recording is sized up front: kit chunks differ in how many
    // meshes they draw, so a later frame may record more than the first one did.
    g.modelMatrices.reserve(fakegl::kRecordingCapacity);
    g.drawVaos.reserve(fakegl::kRecordingCapacity);
    g.brightnessZoneCounts.reserve(fakegl::kRecordingCapacity);
    g.pointLightCounts.reserve(fakegl::kRecordingCapacity);
    g.floats.reserve(fakegl::kRecordingCapacity);
    frame();
    frame();
    // M4.17c: the interface program looks up its per-quad uniform names when the first quad is
    // drawn, and the cache keeps them. In the game that is the menu, on the very first frame.
    // This fixture starts inside a run, which may end on an obstacle in the frames below and
    // show the game over screen: one quad here stands in for the menu.
    renderer.beginFrame(1280, 720, game.camera());
    renderer.submitUi(engine::UiQuad{});
    (void)renderer.endFrame();

    // 600 frames = 10 s: about 80 m of track, several chunk recycles, lane changes and jumps.
    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        const Input input{.play = {.left = i % 97 == 0, .right = i % 61 == 0, .jump = i % 45 == 0}};
        g.modelMatrices.clear();
        g.drawVaos.clear();
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    }
    const std::size_t allocations = g_allocations - before;
    CHECK(allocations == 0);
}

TEST_CASE("Fog: set every frame, saturated before the far plane, the horizon as its color",
          "[game][assets]") {
    STATIC_CHECK(GameView::kFogStart > 0.0F);
    STATIC_CHECK(GameView::kFogStart < GameView::kFogEnd);
    STATIC_CHECK(GameView::kFogEnd < Game::kFarPlane); // nothing reaches the clip plane unfogged
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);

    const auto frame = [&] {
        g.floats.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    };
    frame();
    frame(); // the second frame clears with the game's horizon
    // The solids' pass carries the game's distances, the overlays kNoFog.
    CHECK(g.floats ==
          std::vector<std::pair<GLint, float>>{{fakegl::kLocFogStart, GameView::kFogStart},
                                               {fakegl::kLocFogEnd, GameView::kFogEnd},
                                               {fakegl::kLocFogStart, engine::kNoFog},
                                               {fakegl::kLocFogEnd, engine::kNoFog}});
    CHECK(g.lastFogColor == g.lastClearColor);
    CHECK(g.lastFogColor == game::skyAt(game.timeOfDay()).colors.horizon);
    CHECK(g.lastCameraPosition == game.camera().position);

    const math::Vec3 running = g.lastFogColor;
    game.endRun();
    frame();
    frame();
    CHECK(g.lastFogColor == g.lastSkyHorizon);
    CHECK(g.lastFogColor == running); // game over leaves the sky alone, so the fog too
}

// ------------------------------------------------------------------ M2.8: the distance meter
// M4.17d: the meter is the run hud of game::screens, interface quads in the top-right corner.
// Which digit is where is test_screens' business; here the count of quads tells what the game
// hands it.
TEST_CASE("The run hud shows the distance while the run goes", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);

    const auto uiQuads = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        return renderer.endFrame().uiQuads;
    };

    // "0 m" and "0" before the first update. Beside the hud is Mint's corner, with the line
    // the run opens with (M4.18c); speechQuads counts it, and 0 once she is silent. And the
    // menu is still there, on its way out (M4.25): two seconds on, the hud is alone.
    CHECK(uiQuads() > runHudQuads(0, 0) + speechQuads(game));
    advance(game, 60 * 2); // 2 s at 8 m/s = 16 m, still inside the obstacle-free start chunks
    REQUIRE(game.state() == GameState::Running);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(16.0, 0.5));
    REQUIRE(static_cast<int>(game.distance()) == 16);
    // A digit more than "0 m".
    CHECK(uiQuads() == runHudQuads(16, game.score()) + speechQuads(game));
    CHECK(runHudQuads(16, game.score()) == runHudQuads(0, game.score()) + 1);

    game.endRun();
    // M4.17c: the game over screen is a panel that shows the distance and the coins itself, so
    // the run hud goes. The screen's quads are its eight shapes and the letters of "16 m" among
    // them; "Game: each state draws its own screen" counts them exactly.
    CHECK(uiQuads() > 8 + inked(game::screens::kGameOver) + inked("16 m"));
    advance(game, 60);
    CHECK(uiQuads() > 8 + inked(game::screens::kGameOver) + inked("16 m"));

    press(game, Input{.menu = {.confirm = true}});
    CHECK(game.distance() < 1.0F);
    CHECK(game.score() == 0);
    CHECK(uiQuads() == runHudQuads(0, 0) + speechQuads(game)); // back to "0 m" and "0"
}

// ------------------------------------------------------------------ M4.11b: the skyline
TEST_CASE("GameView hands the sky's skyline to the renderer: its unit, and the hour's windows",
          "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    // The clock stopped at one hour: what the frame shows is that hour's sky.
    const auto lightsAt = [&](float hour) {
        game::GameTuning tuning = shippedTuning();
        tuning.sky.startTime = hour;
        tuning.sky.dayLength = 0.0F;
        const Game game = makeGame(7, tuning);
        const GameView view = makeView(game);
        g.lastSkylineLights = -1.0F;
        g.lastSkylineUnit = -1;
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        return g.lastSkylineLights;
    };

    CHECK(lightsAt(0.5F) == 0.0F); // noon: the windows are dark
    CHECK(g.lastSkylineUnit == engine::kSkylineTextureUnit);
    CHECK(lightsAt(0.0F) == 1.0F); // midnight: all of them
    const float dusk = lightsAt(0.75F);
    CHECK(dusk > 0.0F);
    CHECK(dusk < 0.5F);
    CHECK(dusk == game::skyAt(0.75F).colors.skylineLights);
}

// ------------------------------------------------------------------ M4.10: daylight per slot
TEST_CASE("daylightLevel: outside light times the room's factor, never under the floor",
          "[game][light]") {
    using game::daylightLevel;
    using game::LightTuning;
    STATIC_CHECK(LightTuning{}.outside == 1.0F);
    STATIC_CHECK(LightTuning{}.floor == 0.15F);

    // Full day: the factor itself, once it clears the floor.
    STATIC_CHECK(daylightLevel(1.0F, LightTuning{}) == 1.0F);
    STATIC_CHECK(daylightLevel(0.71F, LightTuning{}) == 0.71F);
    STATIC_CHECK(daylightLevel(0.26F, LightTuning{}) == 0.26F);
    STATIC_CHECK(daylightLevel(0.15F, LightTuning{}) == 0.15F);
    STATIC_CHECK(daylightLevel(0.1F, LightTuning{}) == 0.15F); // a closed room: lamps and floor
    STATIC_CHECK(daylightLevel(0.0F, LightTuning{}) == 0.15F);

    // The outside level scales what comes in; the floor does not move with it.
    constexpr LightTuning dusk{.outside = 0.5F, .floor = 0.15F};
    STATIC_CHECK(daylightLevel(1.0F, dusk) == 0.5F);
    STATIC_CHECK(daylightLevel(0.5F, dusk) == 0.25F);
    STATIC_CHECK(daylightLevel(0.2F, dusk) == 0.15F);
    constexpr LightTuning night{.outside = 0.0F, .floor = 0.15F};
    STATIC_CHECK(daylightLevel(1.0F, night) == 0.15F); // open sky at night is as dark as a cellar
    constexpr LightTuning noFloor{.outside = 1.0F, .floor = 0.0F};
    STATIC_CHECK(daylightLevel(0.0F, noFloor) == 0.0F);
    constexpr LightTuning flooded{.outside = 1.0F, .floor = 1.0F};
    STATIC_CHECK(daylightLevel(0.0F, flooded) == 1.0F);
    SUCCEED("checked at compile time");
}

TEST_CASE("GameView::render hands the renderer one brightness zone per slot", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);
    const GameView view = makeView(game);
    game.setGhost(true);
    const game::LightTuning light = shippedTuning().light;

    // (zStart, zEnd, level) per slot, in z order, from the ring and from the fake driver. The
    // level is the prefab's daylight factor through daylightLevel, with the outside level the
    // sky has at this time of day (M4.10b): nothing is stored per slot.
    const auto expectedWith = [&](const game::LightTuning& tuning) {
        const game::LightTuning now = lightAt(game, tuning);
        std::vector<math::Vec3> out;
        for (const game::PlacedChunk& c : game.track().chunks()) {
            out.push_back(
                math::Vec3(c.zStart, c.zEnd(), game::daylightLevel(c.prefab->daylightFactor, now)));
        }
        std::ranges::sort(out, {}, &math::Vec3::x);
        return out;
    };
    const auto expected = [&] { return expectedWith(light); };
    const auto uploaded = [] {
        std::vector<math::Vec3> out(g.brightnessZones.data(),
                                    g.brightnessZones.data() + g.brightnessZoneUpload);
        std::ranges::sort(out, {}, &math::Vec3::x);
        return out;
    };
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    };

    frame();
    CHECK(g.brightnessZoneUpload == game::Track::kChunkCount);
    CHECK(uploaded() == expected());
    // The count goes up for the solids and back to 0 for the overlay pass.
    REQUIRE(g.brightnessZoneCounts.size() == 2);
    CHECK(std::cmp_equal(g.brightnessZoneCounts[0], game::Track::kChunkCount));
    CHECK(g.brightnessZoneCounts[1] == 0);

    SECTION("a run opens under open sky: the three start slots are at full daylight") {
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            if (c.zStart >= -2.0F * game::ChunkPrefab::kLength) {
                INFO(c.prefab->name << " at " << c.zStart);
                CHECK(c.prefab->hasTag("start"));
                CHECK(c.prefab->exitY == 0.0F);
                CHECK(c.prefab->daylightFactor == 1.0F);
            }
        }
        for (const std::uint32_t seed : {1U, 2U, 3U, 7U, 42U, 1000U}) {
            const Game other = makeGame(seed);
            INFO("seed " << seed);
            CHECK(other.track().chunkAt(-1.0F)->prefab->daylightFactor == 1.0F);
            CHECK(other.track().chunkAt(-13.0F)->prefab->daylightFactor == 1.0F);
        }
    }
    SECTION("the zones follow the ring through a run and a restart, rooms of every kind") {
        std::set<float> levels;
        for (int second = 0; second < 40; ++second) {
            advance(game, 60);
            frame();
            REQUIRE(uploaded() == expected());
            for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
                levels.insert(g.brightnessZones[i].z);
            }
        }
        // Closed rooms sit on the floor; everything else moves with the sun, never above 1.
        CHECK(levels.contains(light.floor));
        CHECK(levels.size() >= 4);
        for (const float level : levels) {
            CHECK(level >= light.floor);
            CHECK(level <= 1.0F);
        }
        game.restart();
        g.brightnessZoneCounts.clear();
        frame();
        CHECK(g.brightnessZoneUpload == game::Track::kChunkCount);
        CHECK(uploaded() == expected());
        CHECK(g.brightnessZoneCounts.size() == 2);
    }
    SECTION("applyTuning: the outside level and the floor show in the next frame") {
        advance(game, 600); // ten seconds in: rooms of several kinds in the ring
        game::GameTuning tuning = shippedTuning();
        tuning.light = game::LightTuning{.outside = 0.5F, .floor = 0.05F};
        game.applyTuning(tuning);
        frame();
        CHECK(uploaded() == expectedWith(tuning.light));
        CHECK(uploaded() != expected());

        tuning.light = game::LightTuning{.outside = 0.0F, .floor = 0.2F}; // night
        game.applyTuning(tuning);
        frame();
        for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
            CHECK(g.brightnessZones[i].z == 0.2F);
        }
    }
}

// ------------------------------------------------------------------ M3.7c: point lights
namespace {

// A lamp or screen in the scene, placed by a chunk or standing on a spawned obstacle (M3.13):
// where it is in the world and how far down the track it sits from the player.
struct Lamp {
    math::Vec3 position;
    math::Vec3 color;
    float radius{0.0F};
    float dz{0.0F};
    bool onObstacle{false};
};

bool sameSpot(math::Vec3 a, math::Vec3 b) {
    return std::fabs(a.x - b.x) < 1e-3F && std::fabs(a.y - b.y) < 1e-3F &&
           std::fabs(a.z - b.z) < 1e-3F;
}

// Every lit asset in the scene, nearest to the player first: the placements in the ring through
// their own transform, and the live obstacles through theirs.
std::vector<Lamp> lampsInRing(const Game& game) {
    std::vector<Lamp> out;
    const float playerZ = game.player().position().z;
    for (const game::PlacedChunk& c : game.track().chunks()) {
        if (c.prefab == nullptr) {
            continue;
        }
        for (const game::Placement& p : c.prefab->placements) {
            if (p.kitAsset == nullptr || !p.kitAsset->light) {
                continue;
            }
            const math::Vec3 pos(p.position.x, c.baseY + p.position.y, c.zEnd() + p.position.z);
            const math::Mat4 model = math::translate(pos) * math::rotateY(math::radians(p.rotY)) *
                                     math::scale(math::Vec3(p.scale, p.scale, p.scale));
            const game::KitLight light = p.kitAsset->light.value_or(game::KitLight{});
            const math::Vec3 world = math::transformPoint(model, light.offset);
            out.push_back({.position = world,
                           .color = light.color,
                           .radius = light.radius,
                           .dz = std::fabs(world.z - playerZ)});
        }
    }
    for (const Obstacle& o : game.obstacles().items()) {
        const game::KitAsset* asset = game.obstacles().specOf(o).asset;
        if (!o.live || !asset->light) {
            continue; // a retired pool entry keeps its old position: it must not shine
        }
        const game::KitLight light = asset->light.value_or(game::KitLight{});
        const math::Vec3 world =
            math::transformPoint(game::ObstacleField::transformOf(o), light.offset);
        out.push_back({.position = world,
                       .color = light.color,
                       .radius = light.radius,
                       .dz = std::fabs(world.z - playerZ),
                       .onObstacle = true});
    }
    std::ranges::sort(out, {}, &Lamp::dz);
    return out;
}

// One frame through `renderer`, then the uploaded lights against lampsInRing: the nearest
// kMaxPointLights of them, each at its spot with its color and reach.
void drawAndCheckLights(Renderer& renderer, const GameView& view, const Game& game) {
    renderer.beginFrame(1280, 720, game.camera());
    view.render(game, renderer);
    (void)renderer.endFrame();

    const std::vector<Lamp> lamps = lampsInRing(game);
    const std::size_t kept = std::min(lamps.size(), Renderer::kMaxPointLights);
    REQUIRE(g.pointLightUpload == kept);
    for (std::size_t i = 0; i < kept; ++i) {
        const math::Vec4 p = g.pointLightPositions[i];
        const auto lamp = std::ranges::find_if(
            lamps, [&](const Lamp& l) { return sameSpot(l.position, math::Vec3(p.x, p.y, p.z)); });
        REQUIRE(lamp != lamps.end());
        CHECK(lamp->radius == p.w);
        CHECK(lamp->color == g.pointLightColors[i]);
        if (kept < lamps.size()) {
            // Nothing kept sits farther from the player than the nearest one dropped.
            CHECK(lamp->dz <= lamps[kept].dz + 1e-3F);
        }
    }
}

// True when the last frame uploaded a light at `spot`.
bool uploadedAt(math::Vec3 spot) {
    for (std::size_t i = 0; i < g.pointLightUpload; ++i) {
        const math::Vec4 p = g.pointLightPositions[i];
        if (sameSpot(spot, math::Vec3(p.x, p.y, p.z))) {
            return true;
        }
    }
    return false;
}

// The shipped tuning with one single-row pattern at full density: `row` on every free metre the
// gap allows.
game::GameTuning onlyPattern(std::string_view row) {
    game::GameTuning tuning = shippedTuning();
    game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
    if (!game::parsePatternRow(row, single.rows[0])) {
        std::abort();
    }
    tuning.spawn.patterns = game::PatternSet{};
    tuning.spawn.patterns.items[0] = single;
    tuning.spawn.patterns.count = 1;
    tuning.difficulty.obstacleDensityStart = 1.0F;
    tuning.difficulty.obstacleDensityEnd = 1.0F;
    return tuning;
}

// The nearest live lit obstacle ahead of the player, or null.
const Obstacle* nearestLitObstacleAhead(const Game& game) {
    const Obstacle* nearest = nullptr;
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live && game.obstacles().specOf(o).asset->light && o.position.z < game.player().z() &&
            (nearest == nullptr || o.position.z > nearest->position.z)) {
            nearest = &o;
        }
    }
    return nearest;
}

} // namespace

TEST_CASE("GameView::render hands the renderer the lamps and screens in the ring, nearest first",
          "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);
    const GameView view = makeView(game);

    drawAndCheckLights(renderer, view, game);
    CHECK(g.pointLightUpload > 0); // the opening chunks have strip lights
    // The count goes up for the solids and back to 0 for the overlay pass.
    REQUIRE(g.pointLightCounts.size() == 2);
    CHECK(std::cmp_equal(g.pointLightCounts[0], g.pointLightUpload));
    CHECK(g.pointLightCounts[1] == 0);

    SECTION("the list follows the ring through a run and a restart") {
        advance(game, 240);
        drawAndCheckLights(renderer, view, game);
        game.restart();
        drawAndCheckLights(renderer, view, game);
    }
}

// ------------------------------------------------------------------ M3.13: lights on obstacles
TEST_CASE("A spawned obstacle with a light shines like a placed one", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    // Dodges on every metre the gap allows: indoors one in four is the kiosk, the only obstacle
    // with a `light` line in kit.txt. Ghost mode, so the run goes on through them.
    Game game = makeGame(31, onlyPattern(".D."));
    const GameView view = makeView(game);
    game.setGhost(true);

    // Run until a kiosk stands a few metres ahead: near enough to be among the nearest 64
    // lights whatever the ring holds.
    const Obstacle* kiosk = nullptr;
    for (int step = 0; step < 60 * 120; ++step) { // two minutes at most
        kiosk = nearestLitObstacleAhead(game);
        if (kiosk != nullptr && game.player().z() - kiosk->position.z < 6.0F) {
            break;
        }
        game.update(kDt, Input{});
    }
    REQUIRE(kiosk != nullptr);
    REQUIRE(game.player().z() - kiosk->position.z < 6.0F);
    REQUIRE(game.state() == GameState::Running);
    const game::KitAsset* asset = game.obstacles().specOf(*kiosk).asset;
    const game::KitLight light = asset->light.value_or(game::KitLight{});
    INFO(asset->name << " at z " << kiosk->position.z << ", player at " << game.player().z());

    SECTION("its light is uploaded at the piece's position plus the model-space offset") {
        drawAndCheckLights(renderer, view, game);
        const math::Vec3 spot = kiosk->position + light.offset; // obstacles are not rotated
        REQUIRE(light.offset != math::Vec3(0.0F, 0.0F, 0.0F));  // or the offset proves nothing
        CHECK(uploadedAt(spot));
        CHECK_FALSE(uploadedAt(kiosk->position)); // not at the pivot on the floor
        // The kit's own numbers: the screen's glow, 1.2 m up and in front of it.
        CHECK(asset->name == "kiosk");
        CHECK(light.radius == 2.0F);
        const std::vector<Lamp> lamps = lampsInRing(game);
        CHECK(std::ranges::any_of(lamps, &Lamp::onObstacle));
    }
    SECTION("a piece behind the player, retired to the pool, stops shining") {
        const math::Vec3 spot = kiosk->position + light.offset;
        const float z = kiosk->position.z;
        for (int step = 0; step < 60 * 20 && kiosk->live; ++step) {
            game.update(kDt, Input{});
        }
        REQUIRE_FALSE(kiosk->live);
        REQUIRE(kiosk->position.z == z); // the pool entry still holds the old position
        drawAndCheckLights(renderer, view, game);
        CHECK_FALSE(uploadedAt(spot));
    }
    SECTION("the lights follow their pieces across an origin rebase") {
        while (game.distance() < Game::kRebaseDistance + 60.0F) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.player().z() > -Game::kRebaseDistance); // the world did shift back
        drawAndCheckLights(renderer, view, game);
        const Obstacle* ahead = nearestLitObstacleAhead(game);
        REQUIRE(ahead != nullptr);
        if (game.player().z() - ahead->position.z < 30.0F) {
            CHECK(uploadedAt(ahead->position + light.offset));
        }
    }
    SECTION("every frame of a long run uploads exactly the lights in the scene") {
        for (int round = 0; round < 20; ++round) {
            advance(game, 120); // two seconds
            drawAndCheckLights(renderer, view, game);
        }
    }
}

TEST_CASE("A run without lit obstacles uploads the chunks' lights and nothing else",
          "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31, onlyPattern(".j.")); // hops only: no kiosk can spawn
    const GameView view = makeView(game);
    game.setGhost(true);
    for (int round = 0; round < 10; ++round) {
        advance(game, 120); // two seconds
        const std::vector<Lamp> lamps = lampsInRing(game);
        CHECK(std::ranges::none_of(lamps, &Lamp::onObstacle));
        REQUIRE(game.obstacles().liveCount() > 0);
        drawAndCheckLights(renderer, view, game);
    }
}

// ------------------------------------------------------------------ M4.6: the post pass
TEST_CASE("A game frame goes through the off-screen target and one post pass", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);
    const GameView view = makeView(game);
    advance(game, 30);

    constexpr int kFrames = 5;
    for (int i = 0; i < kFrames; ++i) {
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        advance(game, 1);
    }
    // One target for the five frames, cleared each time; the window itself is never cleared.
    CHECK(g.liveFramebuffers.size() == 1);
    CHECK(g.clearsOfTarget == kFrames);
    CHECK(g.clearsOfWindow == 0);
    CHECK(g.boundFramebuffer == 0);
    // The sky and the scene into the target, then one post triangle per frame onto the window.
    CHECK(g.skyDraws == kFrames);
    CHECK(g.postDraws == kFrames);
    CHECK(g.postDrawsWithDepthTest == 0);
    CHECK(g.postDrawsBeforeScene == 0);
    CHECK(g.drawsToTarget > 0);
    // The run hud (the distance and the coins) is drawn onto the window, after the post pass:
    // the digits are not graded or vignetted with the scene.
    CHECK(g.drawsToWindow > 0);
    CHECK(g.overlayDrawsBeforePost == 0);
    CHECK(g.drawsToWindow + g.drawsToTarget == g.drawCalls);

    SECTION("the game's own look: a soft vignette, a little more color and contrast, no tint") {
        // GameTuning's `post`, the file's post.* keys (M4.6d): what a run looks like.
        CHECK(g.lastVignette == kRunPost.vignette);
        CHECK(g.lastSaturation == kRunPost.saturation);
        CHECK(g.lastContrast == kRunPost.contrast);
        CHECK(g.lastTint == kRunPost.tint);
        STATIC_CHECK(kRunPost.vignette > 0.0F); // there is a look to see
        STATIC_CHECK(kRunPost.tint == math::Vec3(1.0F, 1.0F, 1.0F));
        // A look, not an effect: mild enough that the palette still reads as the palette.
        STATIC_CHECK(kRunPost.vignette <= 0.6F);
        STATIC_CHECK(kRunPost.saturation >= 1.0F);
        STATIC_CHECK(kRunPost.saturation <= 1.5F);
        STATIC_CHECK(kRunPost.contrast >= 1.0F);
        STATIC_CHECK(kRunPost.contrast <= 1.3F);
    }
    SECTION("the run is drawn with an outline that is gone before the fog closes (M4.6c)") {
        CHECK(g.lastOutline == kRunPost.outline);
        CHECK(g.lastOutlineStart == kRunPost.outlineStart);
        CHECK(g.lastOutlineEnd == kRunPost.outlineEnd);
        STATIC_CHECK(kRunPost.outline > 0.0F);
        STATIC_CHECK(kRunPost.outline <= 1.0F);
        STATIC_CHECK(kRunPost.outlineStart > 0.0F);
        STATIC_CHECK(kRunPost.outlineStart < kRunPost.outlineEnd);
        // Far lines pack into a tangle at the end of the track: none where the fog is full.
        STATIC_CHECK(kRunPost.outlineEnd <= GameView::kFogEnd);
        // Depth becomes metres with the chase camera's own clip planes.
        CHECK(g.lastNear == game.camera().zNear);
        CHECK(g.lastFar == game.camera().zFar);
        CHECK(g.lastFar == Game::kFarPlane);
        CHECK(g.lastDepthUnit >= 2); // not the palette's or the mask's unit
    }
    SECTION("each screen has its own picture: the post settings follow the state") {
        const auto frame = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
        };
        const auto uploaded = [&](const engine::PostSettings& post) {
            frame();
            return g.lastVignette == post.vignette && g.lastSaturation == post.saturation &&
                   g.lastContrast == post.contrast && g.lastTint == post.tint &&
                   g.lastOutline == post.outline && g.lastOutlineStart == post.outlineStart &&
                   g.lastOutlineEnd == post.outlineEnd;
        };
        // M4.6d: the run's look is the tuning's, and the game hands it to the view.
        const auto same = [](const engine::PostSettings& a, const engine::PostSettings& b) {
            return a.vignette == b.vignette && a.saturation == b.saturation &&
                   a.contrast == b.contrast && a.tint == b.tint && a.outline == b.outline &&
                   a.outlineStart == b.outlineStart && a.outlineEnd == b.outlineEnd;
        };
        CHECK(same(game.postTuning(), kRunPost));
        CHECK(same(GameView::postOf(GameState::Running, kRunPost), kRunPost));

        // Each look is the state's once the change has arrived; on the way it is a blend of
        // the two, which test_game_transitions.cpp looks at.
        REQUIRE(game.state() == GameState::Running);
        arrive(game);
        CHECK(uploaded(kRunPost));
        press(game, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        arrive(game);
        CHECK(uploaded(GameView::postOf(GameState::Paused, kRunPost)));
        press(game, kConfirm); // resumed: the run's look is back
        arrive(game);
        CHECK(uploaded(kRunPost));
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        arrive(game);
        CHECK(uploaded(GameView::postOf(GameState::GameOver, kRunPost)));
        press(game, kConfirm); // retried: the run's look again
        REQUIRE(game.state() == GameState::Running);
        arrive(game);
        CHECK(uploaded(kRunPost));
    }
    SECTION("postOf: the run's look in a run, a screen's constant with the run's outline else") {
        // A look no file has, so that every field tells where it came from.
        constexpr engine::PostSettings run{.vignette = 0.11F,
                                           .saturation = 1.22F,
                                           .contrast = 0.93F,
                                           .tint = math::Vec3(0.9F, 0.8F, 0.7F),
                                           .outline = 0.37F,
                                           .outlineStart = 7.0F,
                                           .outlineEnd = 19.0F};
        const engine::PostSettings running = GameView::postOf(GameState::Running, run);
        CHECK(running.vignette == run.vignette);
        CHECK(running.saturation == run.saturation);
        CHECK(running.contrast == run.contrast);
        CHECK(running.tint == run.tint);
        CHECK(running.outline == run.outline);
        CHECK(running.outlineStart == run.outlineStart);
        CHECK(running.outlineEnd == run.outlineEnd);

        // The menu shows the scene as a run does (M4.17e): the runner stands in the picture.
        const engine::PostSettings menu = GameView::postOf(GameState::Menu, run);
        CHECK(menu.vignette == run.vignette);
        CHECK(menu.saturation == run.saturation);
        CHECK(menu.contrast == run.contrast);
        CHECK(menu.tint == run.tint);
        CHECK(menu.outline == run.outline);

        for (const GameState state : {GameState::Paused, GameState::GameOver}) {
            CAPTURE(static_cast<int>(state));
            const engine::PostSettings& own =
                state == GameState::GameOver ? GameView::kGameOverPost : GameView::kScreenPost;
            const engine::PostSettings screen = GameView::postOf(state, run);
            CHECK(screen.vignette == own.vignette); // its own picture
            CHECK(screen.saturation == own.saturation);
            CHECK(screen.contrast == own.contrast);
            CHECK(screen.tint == own.tint);
            CHECK(screen.outline == run.outline); // the run's line: it does not jump
            CHECK(screen.outlineStart == run.outlineStart);
            CHECK(screen.outlineEnd == run.outlineEnd);
        }
    }
    SECTION("applyTuning: another look shows in the next frame, with no restart") {
        const auto frame = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
        };
        arrive(game);
        frame();
        REQUIRE(g.lastVignette == kRunPost.vignette);
        const std::uint32_t seed = game.seed();
        const float distance = game.distance();

        game::GameTuning tuning = shippedTuning();
        tuning.post.vignette = 0.2F;
        tuning.post.saturation = 0.8F;
        tuning.post.contrast = 1.4F;
        tuning.post.outline = 1.0F;
        tuning.post.outlineStart = 5.0F;
        tuning.post.outlineEnd = 12.0F;
        game.applyTuning(tuning);
        frame();
        CHECK(g.lastVignette == 0.2F);
        CHECK(g.lastSaturation == 0.8F);
        CHECK(g.lastContrast == 1.4F);
        CHECK(g.lastOutline == 1.0F);
        CHECK(g.lastOutlineStart == 5.0F);
        CHECK(g.lastOutlineEnd == 12.0F);
        CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F)); // no key for it: a run has no tint
        CHECK(game.seed() == seed);                        // the same run, where it was
        CHECK(game.distance() == distance);

        // A screen keeps its own picture and takes the new line.
        press(game, kEscape);
        arrive(game);
        frame();
        CHECK(g.lastVignette == GameView::kScreenPost.vignette);
        CHECK(g.lastSaturation == GameView::kScreenPost.saturation);
        CHECK(g.lastTint == GameView::kScreenPost.tint);
        CHECK(g.lastOutline == 1.0F);
        CHECK(g.lastOutlineStart == 5.0F);
        CHECK(g.lastOutlineEnd == 12.0F);
    }
    SECTION("a screen's picture steps back from the run's, and game over leans red") {
        // M4.17c: the panel carries the text, so the picture beside it only has to be calmer
        // than the run's: darker, no more vivid, and still in colour. Before the panel it had
        // to be dark and gray enough for white text to read on it.
        constexpr math::Vec3 screen = GameView::kScreenPost.tint;
        STATIC_CHECK(screen.x == screen.y); // gray: no color cast behind the menu and the pause
        STATIC_CHECK(screen.y == screen.z);
        STATIC_CHECK(screen.x >= 0.5F);  // the scene is still there to look at
        STATIC_CHECK(screen.x <= 0.85F); // and plainly darker than the run's 1
        STATIC_CHECK(GameView::kScreenPost.saturation < kRunPost.saturation);
        STATIC_CHECK(GameView::kScreenPost.saturation >= 0.5F); // in colour
        STATIC_CHECK(GameView::kScreenPost.vignette >= kRunPost.vignette);

        constexpr math::Vec3 over = GameView::kGameOverPost.tint;
        STATIC_CHECK(over.x > over.y); // a lean to red, not a red screen
        STATIC_CHECK(over.y == over.z);
        STATIC_CHECK(over.x < 1.5F * over.y);
        STATIC_CHECK(over.x <= screen.x); // no channel brighter than behind the pause
        STATIC_CHECK(over.y > 0.0F);
        STATIC_CHECK(GameView::kGameOverPost.saturation < GameView::kScreenPost.saturation);
        STATIC_CHECK(GameView::kGameOverPost.saturation >
                     0.0F); // the fallen runner keeps its colour
    }
    SECTION("the inspect mode shows the true palette: no vignette, no grade") {
        const auto frame = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            view.render(game, renderer);
            (void)renderer.endFrame();
        };
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == 0.0F);
        CHECK(g.lastSaturation == 1.0F);
        CHECK(g.lastContrast == 1.0F);
        CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F));
        CHECK(g.lastOutline == 0.0F); // and no line: the walk shows the meshes as they are

        game.update(kDt, Input{.toggleInspect = true}); // and the look is back with the run
        REQUIRE_FALSE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == kRunPost.vignette);
        CHECK(g.lastSaturation == kRunPost.saturation);

        game.endRun(); // the walk lifts a screen's picture as well, in any state
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == 0.0F);
        CHECK(g.lastSaturation == 1.0F);
        CHECK(g.lastContrast == 1.0F);
        CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F));
    }
}

// ------------------------------------------------------------------ M4.2: the blend between steps
TEST_CASE("Game blends the feet and the chase camera between the last two steps",
          "[game][step][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);
    advance(game, 60);
    REQUIRE(game.state() == GameState::Running);

    const engine::Camera stepStart = game.camera();
    const math::Vec3 feetStart = game.player().position();
    game.update(kDt, Input{.play = {.right = true}});
    const math::Vec3 feetEnd = game.player().position();
    REQUIRE(feetEnd.z < feetStart.z);
    REQUIRE(feetEnd.x > feetStart.x);
    const float dz = feetEnd.z - feetStart.z;

    SECTION("alpha 0 is where the step started, alpha 1 where it ended") {
        CHECK(game.camera(0.0F).position == stepStart.position);
        CHECK(game.camera(0.0F).target == stepStart.target);

        const engine::Camera end = game.camera(1.0F);
        const float floor = game.track().floorAt(feetEnd.z);
        CHECK_THAT(end.position.z, Catch::Matchers::WithinAbs(
                                       static_cast<double>(feetEnd.z + Game::kCameraBack), 1e-4));
        CHECK_THAT(end.position.y, Catch::Matchers::WithinAbs(
                                       static_cast<double>(floor + Game::kCameraHeight), 1e-4));
        CHECK_THAT(end.target.z, Catch::Matchers::WithinAbs(
                                     static_cast<double>(feetEnd.z - Game::kLookAhead), 1e-4));
        CHECK(game.camera().position == end.position); // the default is the current step
        CHECK(game.camera().target == end.target);
    }
    SECTION("in between, eye and target move in proportion") {
        for (const float alpha : {0.25F, 0.5F, 0.75F}) {
            const engine::Camera cam = game.camera(alpha);
            INFO("alpha " << alpha);
            CHECK_THAT(cam.position.z,
                       Catch::Matchers::WithinAbs(
                           static_cast<double>(stepStart.position.z + (dz * alpha)), 1e-4));
            CHECK_THAT(cam.target.z,
                       Catch::Matchers::WithinAbs(
                           static_cast<double>(stepStart.target.z + (dz * alpha)), 1e-4));
            CHECK(cam.position.x == 0.0F); // the camera stays on the centre line
            CHECK(cam.zFar == Game::kFarPlane);
            CHECK(cam.up == stepStart.up);
        }
    }
    SECTION("render moves only the runner and the kitten, by the blended step") {
        const auto modelsAt = [&](float alpha) {
            g.modelMatrices.clear();
            renderer.beginFrame(1280, 720, game.camera(alpha));
            view.render(game, renderer, alpha);
            (void)renderer.endFrame();
            return g.modelMatrices;
        };
        const std::vector<math::Mat4> start = modelsAt(0.0F);
        const std::vector<math::Mat4> half = modelsAt(0.5F);
        const std::vector<math::Mat4> end = modelsAt(1.0F);
        REQUIRE(start.size() == end.size());
        REQUIRE(half.size() == end.size());

        // Column 3 is the translation: m[14] is z. The same scene is drawn in the same order.
        std::size_t moved = 0;
        for (std::size_t i = 0; i < end.size(); ++i) {
            const float shift = end[i].m[14] - start[i].m[14];
            if (shift == 0.0F) {
                CHECK(half[i].m[14] == end[i].m[14]); // a chunk, an obstacle, a coin
                continue;
            }
            ++moved;
            CHECK_THAT(shift, Catch::Matchers::WithinAbs(static_cast<double>(dz), 1e-4));
            CHECK_THAT(half[i].m[14] - start[i].m[14],
                       Catch::Matchers::WithinAbs(static_cast<double>(dz * 0.5F), 1e-4));
        }
        CHECK(moved == RunnerRig::kPartCount + KittenRig::kPartCount);
    }
    SECTION("render with the default alpha draws the current step") {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        const std::vector<math::Mat4> byDefault = g.modelMatrices;

        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera(1.0F));
        view.render(game, renderer, 1.0F);
        (void)renderer.endFrame();
        REQUIRE(byDefault.size() == g.modelMatrices.size());
        for (std::size_t i = 0; i < byDefault.size(); ++i) {
            CHECK(byDefault[i].m == g.modelMatrices[i].m);
        }
    }
}

TEST_CASE("Game has nothing to blend across a restart, game over or the orbit walk",
          "[game][step][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true); // four seconds in: far from the start line, whatever the seed laid
    advance(game, 240);
    REQUIRE(game.state() == GameState::Running);
    const float farZ = game.player().z();
    REQUIRE(farZ < -10.0F);

    const auto settled = [&] {
        return game.camera(0.0F).position == game.camera(1.0F).position &&
               game.camera(0.0F).target == game.camera(1.0F).target &&
               game.camera(0.5F).position == game.camera(1.0F).position;
    };

    SECTION("a fresh game starts on the menu's shot, settled, and a run on the chase camera") {
        // The step that starts the run has moved nothing yet: the camera is still the menu's.
        const Game fresh = makeGame(7);
        CHECK(fresh.camera(0.0F).position == fresh.camera(1.0F).position);
        CHECK_THAT(fresh.camera().position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kMenuCameraBack), 1e-5));
        CHECK_THAT(fresh.camera().position.y,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kMenuCameraHeight), 1e-5));
        CHECK(fresh.camera().zFar == Game::kFarPlane);
        // `game` is far into its run: behind and above the player.
        CHECK_THAT(game.camera().position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(farZ + Game::kCameraBack), 1e-4));
        CHECK_THAT(game.camera().position.y - game.track().floorAt(farZ),
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraHeight), 1e-5));
    }
    SECTION("restart() jumps the camera back to the start line, no sweep") {
        game.restart();
        CHECK(settled());
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));
    }
    SECTION("confirm from game over does the same within its step") {
        game.endRun();
        advance(game, 3);
        press(game, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(settled());
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));

        // The first step of the new run blends from the start line, not from the old run.
        game.update(kDt, Input{});
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));
        CHECK(game.camera(1.0F).position.z < Game::kCameraBack);
        CHECK(game.camera(1.0F).position.z > Game::kCameraBack - 1.0F);
    }
    SECTION("game over: the frozen camera is the same at any alpha") {
        game.endRun();
        game.update(kDt, Input{});
        CHECK(settled());
        CHECK_THAT(game.camera(0.3F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(farZ + Game::kCameraBack), 1e-4));
    }
    SECTION("the orbit camera ignores alpha, and leaving it resumes settled") {
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const engine::Camera orbit = game.camera(1.0F);
        CHECK(game.camera(0.0F).position == orbit.position);
        CHECK(game.camera(0.5F).target == orbit.target);

        game.update(kDt, Input{.inspect = {.orbitYaw = 0.3F}});
        CHECK_FALSE(game.camera(1.0F).position == orbit.position);       // the orbit moved
        CHECK(game.camera(0.0F).position == game.camera(1.0F).position); // and is not blended

        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE_FALSE(game.inspector().active());
        // The frame that leaves the walk already runs a step: alpha 0 is where the run paused.
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(farZ + Game::kCameraBack), 1e-4));
    }
}
