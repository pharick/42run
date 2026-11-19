// M4.17e: the menu's shot. On the menu the camera stands close, at eye level and to the left of
// the runner, looking down the track; she is turned round to face it and waits, the kitten sits
// at her feet facing it too, and the scene is as bright as a run. When the first run starts the
// camera travels to the chase view while the two turn back, on the transition's clock, with no
// cut. Nothing else in the game shows the shot: not a retry, not a pause.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/renderer.hpp"
#include "game/game.hpp"
#include "game/play/input.hpp"
#include "game/rig/kitten.hpp"
#include "game/rig/runner.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "support/assets.hpp"
#include "support/fake_gl.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

using engine::Camera;
using game::Game;
using game::GameState;
using game::Input;
using game::KittenRig;
using game::RunnerRig;
using harness::arrive;
using harness::kConfirm;
using harness::kEscape;
using harness::makeGame;
using harness::makeMenuGame;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step

bool about(float a, float b, float eps = 1e-4F) {
    return std::fabs(a - b) <= eps;
}

bool sameCamera(const Camera& a, const Camera& b) {
    return a.position == b.position && a.target == b.target;
}

// The chase camera as PLAN.md has it, for where the player of `game` stands.
bool isChase(const Game& game) {
    const Camera cam = game.camera();
    const math::Vec3 at = game.player().position();
    const float floor = game.track().floorAt(at.z);
    return about(cam.position.x, 0.0F) && about(cam.position.y, floor + Game::kCameraHeight) &&
           about(cam.position.z, at.z + Game::kCameraBack) && about(cam.target.x, 0.0F) &&
           about(cam.target.y, floor + Game::kLookAtHeight) &&
           about(cam.target.z, at.z - Game::kLookAhead);
}

// Which way the runner's body faces along the track: -1 down it, +1 back up it, toward +z,
// where the cameras are. The meshes face +z in their own space.
float runnerFacing(const Game& game) {
    const auto pose = game.runnerRig().pose(game.feet());
    const math::Mat4& pelvis = pose.at(static_cast<std::size_t>(RunnerRig::Part::Pelvis));
    return pelvis.at(2, 2);
}

// And across it: negative toward -x, which is the left of the menu's picture, where the panel
// is.
float runnerSideways(const Game& game) {
    const auto pose = game.runnerRig().pose(game.feet());
    const math::Mat4& pelvis = pose.at(static_cast<std::size_t>(RunnerRig::Part::Pelvis));
    return pelvis.at(0, 2);
}

float kittenFacing(const Game& game) {
    const math::Vec3 feet = game.feet();
    const float z = feet.z + game.kittenRig().offsetZ();
    const auto pose = game.kittenRig().pose(game.track().floorAt(z), z);
    const math::Mat4& hips = pose.at(static_cast<std::size_t>(KittenRig::Part::Hips));
    return hips.at(2, 2);
}

} // namespace

TEST_CASE("On the menu the camera stands close, at eye level, to the left of the runner",
          "[game][menu][assets]") {
    fakegl::install();
    const Game game = makeMenuGame(7);
    REQUIRE(game.state() == GameState::Menu);
    const Camera cam = game.camera();
    const math::Vec3 player = game.player().position();

    SECTION("it is the menu's camera, and that is where the constants say") {
        CHECK(sameCamera(cam, game.menuCamera()));
        CHECK(about(cam.position.x, player.x - Game::kMenuCameraSide));
        CHECK(about(cam.position.y, Game::kMenuCameraHeight));
        CHECK(about(cam.position.z, player.z + Game::kMenuCameraBack));
        CHECK(cam.zFar == Game::kFarPlane);
        CHECK(cam.up == math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("it looks straight down the track: nothing behind the start line is in the shot") {
        CHECK(cam.target.x == cam.position.x); // no turn to either side
        CHECK(cam.target.z < cam.position.z - 5.0F);
        CHECK(std::fabs(cam.target.y - cam.position.y) < 0.5F); // and all but level
    }
    SECTION("it is closer and lower than the chase camera, and it is settled") {
        STATIC_CHECK(Game::kMenuCameraBack < Game::kCameraBack);
        STATIC_CHECK(Game::kMenuCameraHeight < Game::kCameraHeight);
        STATIC_CHECK(Game::kMenuCameraHeight < 1.7F); // under the top of her head
        STATIC_CHECK(Game::kMenuCameraSide > 0.5F);
        CHECK(sameCamera(game.camera(0.0F), game.camera(1.0F)));
    }
    SECTION("the runner is in front of it, to the right of the middle, feet and head in frame") {
        const math::Mat4 view = cam.view();
        const math::Vec3 feet = math::transformPoint(view, player);
        const math::Vec3 head = math::transformPoint(view, player + math::Vec3(0.0F, 1.7F, 0.0F));
        REQUIRE(feet.z < 0.0F); // in front: view space looks down -z
        const float halfHeight = std::tan(0.5F * cam.fovY);
        const float halfWidth = halfHeight * (16.0F / 9.0F);
        // Across the picture, -1 the left edge and +1 the right one.
        const float across = (feet.x / -feet.z) / halfWidth;
        CHECK(across > 0.3F); // right of the panel, which ends at the middle
        CHECK(across < 0.8F); // and not at the edge
        CHECK(feet.y / -feet.z > -halfHeight);
        CHECK(head.y / -head.z < halfHeight);
    }
    SECTION("and so is the kitten, between her and the middle") {
        const float z = player.z + game.kittenRig().offsetZ();
        const math::Vec3 kitten = math::transformPoint(
            cam.view(), math::Vec3(game.kittenRig().x(), game.track().floorAt(z), z));
        REQUIRE(kitten.z < 0.0F);
        const float halfHeight = std::tan(0.5F * cam.fovY);
        const float across = (kitten.x / -kitten.z) / (halfHeight * (16.0F / 9.0F));
        CHECK(across > 0.05F);
        CHECK(across < 0.8F);
        CHECK(kitten.y / -kitten.z > -halfHeight);
    }
}

TEST_CASE("On the menu the runner waits facing the camera, and the kitten sits facing it too",
          "[game][menu][assets]") {
    fakegl::install();
    Game game = makeMenuGame(7);

    SECTION("from the first frame: turned round, the wait full, the kitten sat") {
        CHECK(about(game.runnerRig().joints().turn, RunnerRig::kMenuTurn, 1e-5F));
        CHECK(game.runnerRig().idleWeight() == 1.0F);
        CHECK(game.runnerRig().runWeight() == 0.0F);
        CHECK(about(game.kittenRig().joints().turn, math::kPi, 1e-5F));
        CHECK(game.kittenRig().sitWeight() == 1.0F);
        CHECK(runnerFacing(game) > 0.7F); // toward +z, where the camera is
        CHECK(kittenFacing(game) > 0.5F); // the sit tips its hips, so not a full 1
    }
    SECTION("she is three-quarter on: turned a little to the panel, not square to the camera") {
        CHECK(runnerSideways(game) < -0.4F); // toward the left of the picture
        CHECK(runnerSideways(game) > -0.75F);
        CHECK(runnerFacing(game) < 0.95F);
        CHECK(std::fabs(game.kittenRig().pose(0.0F, 0.0F).at(0).at(0, 2)) < 0.05F); // it is square
    }
    SECTION("it stays so while the menu is up, and she breathes") {
        const float chest = game.runnerRig().joints().chest;
        bool moved = false;
        for (int step = 0; step < 240; ++step) {
            game.update(kStep, Input{});
            moved = moved || std::fabs(game.runnerRig().joints().chest - chest) > 0.01F;
        }
        CHECK(moved);
        CHECK(about(game.runnerRig().joints().turn, RunnerRig::kMenuTurn, 1e-5F));
        CHECK(game.runnerRig().idleWeight() == 1.0F);
        CHECK(game.kittenRig().sitWeight() == 1.0F);
        CHECK(sameCamera(game.camera(), game.menuCamera()));
        CHECK(game.player().position() == math::Vec3(0.0F, 0.0F, 0.0F)); // nothing ran
    }
    SECTION("the kitten is at her feet: in close beside them, nearer than in a run") {
        const KittenRig& kitten = game.kittenRig();
        CHECK(about(kitten.x(), game.player().x() + KittenRig::kMenuOffsetX, 1e-3F));
        CHECK(about(kitten.offsetZ(), KittenRig::kMenuOffsetZ, 1e-5F));
        CHECK(std::fabs(kitten.x() - game.player().x()) < 0.5F);
    }
    SECTION("her feet are where the player stands: the turn is about that point") {
        const auto pose = game.runnerRig().pose(game.feet());
        const math::Mat4& pelvis = pose.at(static_cast<std::size_t>(RunnerRig::Part::Pelvis));
        CHECK(about(pelvis.at(0, 3), game.player().x()));
        CHECK(about(pelvis.at(2, 3), game.player().z()));
    }
}

TEST_CASE("Starting the first run carries the camera to the chase view as the two turn back",
          "[game][menu][assets]") {
    fakegl::install();
    Game game = makeMenuGame(7);
    game.update(kStep, kConfirm);
    REQUIRE(game.state() == GameState::Running);

    SECTION("the step that starts the run cuts nothing: still the shot, still turned round") {
        CHECK(sameCamera(game.camera(), game.menuCamera()));
        CHECK(about(game.runnerRig().joints().turn, RunnerRig::kMenuTurn, 1e-5F));
    }
    SECTION("on the way everything moves one way, and nothing jumps") {
        float side = game.camera().position.x;
        float height = game.camera().position.y;
        float turn = game.runnerRig().joints().turn;
        float kittenTurn = game.kittenRig().joints().turn;
        bool oneWay = true;
        float largestTurn = 0.0F;
        int between = 0;
        for (int step = 0; step < 120 && !game.screenReady(); ++step) {
            game.update(kStep, Input{});
            const Camera cam = game.camera();
            const float nowTurn = game.runnerRig().joints().turn;
            oneWay = oneWay && cam.position.x >= side && cam.position.y >= height &&
                     nowTurn <= turn && game.kittenRig().joints().turn <= kittenTurn;
            largestTurn = std::max(largestTurn, turn - nowTurn);
            between += (cam.position.x > -Game::kMenuCameraSide && cam.position.x < 0.0F) ? 1 : 0;
            side = cam.position.x;
            height = cam.position.y;
            turn = nowTurn;
            kittenTurn = game.kittenRig().joints().turn;
        }
        CHECK(oneWay);
        CHECK(between > 10);
        CHECK(largestTurn < 0.25F); // radians a step: the turn spread over the whole way
    }
    SECTION("half way the camera is between the two and she is side on") {
        const int half = static_cast<int>(std::lround(0.5F * Game::kScreenTime / kStep));
        for (int step = 0; step < half; ++step) {
            game.update(kStep, Input{});
        }
        const Camera cam = game.camera();
        CHECK(cam.position.x < -0.3F);
        CHECK(cam.position.x > -Game::kMenuCameraSide + 0.3F);
        CHECK(cam.position.y > Game::kMenuCameraHeight + 0.2F);
        CHECK(cam.position.y < Game::kCameraHeight - 0.2F);
        CHECK(about(game.runnerRig().joints().turn, 0.5F * RunnerRig::kMenuTurn, 0.05F));
        CHECK(runnerFacing(game) < 0.5F);  // no longer to the camera
        CHECK(runnerFacing(game) > -0.9F); // not yet down the track
    }
    SECTION("arrived, the picture is exactly the run's: the chase camera, both facing ahead") {
        arrive(game);
        CHECK(isChase(game));
        CHECK(game.runnerRig().joints().turn == 0.0F);
        CHECK(game.kittenRig().joints().turn == 0.0F);
        CHECK(game.runnerRig().idleWeight() == 0.0F);
        CHECK(runnerFacing(game) < -0.9F);
        CHECK(kittenFacing(game) < -0.5F);
        CHECK(game.kittenRig().offsetZ() == KittenRig::kOffsetZ); // back a step behind her
        // And it stays the run's.
        for (int step = 0; step < 60; ++step) {
            game.update(kStep, Input{});
        }
        CHECK(isChase(game));
        CHECK(game.runnerRig().joints().turn == 0.0F);
    }
    SECTION("the run goes while it happens: she covers ground from the first step") {
        const float before = game.distance();
        game.update(kStep, Input{});
        CHECK(game.distance() > before);
        CHECK(game.runnerRig().runWeight() > 0.0F);
    }
}

TEST_CASE("Nothing else shows the menu's shot: not a retry, not a pause", "[game][menu][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true);
    arrive(game);
    REQUIRE(isChase(game));

    SECTION("a pause and a resume keep the chase camera and the way she faces") {
        game.update(kStep, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        CHECK(isChase(game));
        arrive(game);
        game.update(kStep, kEscape);
        REQUIRE(game.state() == GameState::Running);
        for (int step = 0; step < 40; ++step) {
            game.update(kStep, Input{});
            CHECK(game.runnerRig().joints().turn == 0.0F);
        }
        CHECK(isChase(game));
    }
    SECTION("a retry starts on the chase camera, facing down the track, with no wait") {
        game.endRun();
        arrive(game);
        game.update(kStep, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        CHECK(isChase(game));
        CHECK(game.runnerRig().joints().turn == 0.0F);
        CHECK(game.kittenRig().joints().turn == 0.0F);
        CHECK(game.runnerRig().idleWeight() == 0.0F);
        game.update(kStep, Input{});
        CHECK(isChase(game));
        CHECK(runnerFacing(game) < -0.9F);
    }
    SECTION("a game over keeps the chase camera too") {
        game.endRun();
        arrive(game);
        CHECK(isChase(game));
    }
}

TEST_CASE("The menu shows the scene as a run does: the run's look, not a screen's",
          "[game][menu][view][assets]") {
    fakegl::install();
    engine::Renderer renderer = assets::makeRenderer();
    Game game = makeMenuGame(7);
    const game::GameView view = harness::makeView(game);
    const fakegl::State& g = fakegl::g;
    const engine::PostSettings run = game::GameTuning{}.post;

    renderer.beginFrame(1600, 900, game.camera());
    view.render(game, renderer);
    (void)renderer.endFrame();
    CHECK(g.lastVignette == run.vignette);
    CHECK(g.lastSaturation == run.saturation);
    CHECK(g.lastContrast == run.contrast);
    CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F)); // no darkening: she stands in the picture
    CHECK(g.lastOutline == run.outline);

    // And so the start changes nothing of the look: one picture from the menu into the run.
    game.update(kStep, kConfirm);
    for (int step = 0; step < 15; ++step) {
        game.update(kStep, Input{});
    }
    renderer.beginFrame(1600, 900, game.camera());
    view.render(game, renderer);
    (void)renderer.endFrame();
    CHECK(g.lastVignette == run.vignette);
    CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F));
}
