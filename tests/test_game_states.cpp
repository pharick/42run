// M4.7: game::Game, the screens around the run: the menu, the pause, the game over and the
// orbit walk. Which input moves the game between them, what each one freezes, the best distance,
// and the screen each state draws, through support/fake_gl.hpp with the real assets/ copy. The
// run itself is in test_game.cpp.

#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/renderer.hpp"
#include "game/game.hpp"
#include "game/inspector.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/player.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/view/screens.hpp"
#include "game/world/chunk.hpp"
#include "game/world/daylight.hpp"
#include "game/world/sky.hpp"
#include "game/world/track.hpp"
#include "support/alloc_counter.hpp"
#include "support/fake_gl.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

using assets::makeRenderer;
using assets::shippedTuning;
using engine::FrameStats;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::GameView;
using game::Input;
using game::PlayerState;
using harness::advance;
using harness::arrive;
using harness::inked;
using harness::kConfirm;
using harness::kDt;
using harness::kEscape;
using harness::lightAt;
using harness::makeGame;
using harness::makeMenuGame;
using harness::makeView;
using harness::press;
using harness::runHudQuads;
using harness::speechQuads;

namespace {

using fakegl::g;

// ------------------------------------------------------------------ helpers
// Q: out of the game, from any screen.
constexpr Input kQ{.menu = {.back = true}};

} // namespace

// ------------------------------------------------------------------ M3.8: the orbit walk
TEST_CASE("F1 pauses the run for the orbit walk and F1 again resumes it", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    const GameView view = makeView(game);
    advance(game, 60);
    REQUIRE(game.state() == GameState::Running);
    CHECK_FALSE(game.inspector().active());

    const float distance = game.distance();
    const float runTime = game.runTime();
    const std::size_t live = game.obstacles().liveCount();
    const engine::Camera runner = game.camera();
    const auto frame = [&] {
        g.floats.clear();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        return renderer.endFrame();
    };
    (void)frame();
    CHECK(g.floats.front().second == GameView::kFogStart); // running: the real fog

    game.update(kDt, Input{.toggleInspect = true});
    REQUIRE(game.inspector().active());

    SECTION("nothing advances, whatever the play input") {
        advance(game, 120, Input{.play = {.left = true, .jump = true}});
        advance(game, 120, Input{.menu = {.confirm = true}, .play = {.right = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(game.distance() == distance);
        CHECK(game.runTime() == runTime);
        CHECK(game.obstacles().liveCount() == live);
        CHECK(game.player().lane() == 0);
        CHECK(game.player().state() == PlayerState::Grounded);
    }
    SECTION("the camera orbits the slot under the player at Inspector::kDistance, fog lifted") {
        const engine::Camera orbit = game.camera();
        CHECK_FALSE(orbit.position == runner.position);
        CHECK(orbit.zFar == Game::kFarPlane);
        const game::PlacedChunk* slot = game.track().chunkAt(game.player().z());
        REQUIRE(slot != nullptr);
        CHECK(orbit.target.z == (slot->zStart + slot->zEnd()) * 0.5F);
        CHECK(orbit.target.y == slot->baseY + game::Inspector::kHeight);
        CHECK_THAT(
            static_cast<double>(math::length(orbit.position - orbit.target)),
            Catch::Matchers::WithinAbs(static_cast<double>(game::Inspector::kDistance), 1e-3));
        (void)frame();
        CHECK(g.floats.front().second == engine::kNoFog);
    }
    SECTION("the wireframes are on by default: the player box and one per live obstacle") {
        const FrameStats on = frame();
        CHECK(static_cast<std::size_t>(on.wireframes) == 1 + game.obstacles().liveCount());
        CHECK(game.obstacles().liveCount() > 0);
        CHECK(on.drawCalls == on.submitted + on.blendedDraws + on.wireframes + on.uiQuads);
        game.update(kDt, Input{.inspect = {.toggleWireframe = true}});
        CHECK_FALSE(game.inspector().wireframes());
        CHECK(frame().wireframes == 0);
    }
    SECTION("F1 again resumes on that very frame: one step on, runner camera, fog back") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK_FALSE(game.inspector().active());
        // The toggle frame already runs: one frame of movement, no more, from where it paused.
        CHECK(game.distance() > distance);
        CHECK(game.distance() < distance + (kDt * game.speed()) + 1e-3F);
        CHECK(game.camera().position.y == runner.position.y);
        CHECK(game.camera().position.z < runner.position.z);
        CHECK(game.camera().position.z > runner.position.z - 0.3F);
        (void)frame();
        CHECK(g.floats.front().second == GameView::kFogStart);
        CHECK(frame().wireframes == 0); // no overlay outside the walk
        advance(game, 10);
        CHECK(game.distance() > distance + 1.0F);
    }
    SECTION("a restart leaves the walk") {
        game.restart();
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Running);
    }
}

// ------------------------------------------------------------------ M2.7: game over + restart
TEST_CASE("Game over ignores the run's controls; confirm and the inspect toggle still act",
          "[game][assets]") {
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

    advance(game, 120, Input{.play = {.left = true, .jump = true}});
    advance(game, 120, Input{.play = {.right = true}});
    CHECK(game.state() == GameState::GameOver);
    CHECK(game.player().z() == z);
    CHECK(game.player().x() == x);
    CHECK(game.player().lane() == lane);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.runTime() == t);
    CHECK(game.camera().position == cam.position);
    CHECK(game.camera().target == cam.target);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(static_cast<double>(-z), 1e-6));

    SECTION("F1 still works on the game-over screen: Enter steps slots, confirm does not restart") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        CHECK(game.state() == GameState::GameOver);
        const std::size_t slot = game.inspector().slot();
        press(game, Input{.menu = {.confirm = true}, .inspect = {.nextSlot = true}});
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.inspector().slot() == (slot + 1) % game::Track::kChunkCount);
        game.update(kDt, Input{.toggleInspect = true});
        press(game, Input{.menu = {.confirm = true}});
        CHECK(game.state() == GameState::Running);
    }
    SECTION("endRun twice is one game over") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == t);
    }
}

// ------------------------------------------------------------------ M4.7: menu, pause, game over
namespace {

// Everything a paused or waiting game must leave alone.
struct Frozen {
    float distance;
    float runTime;
    float speed;
    math::Vec3 player;
    int lane;
    int score;
    std::size_t obstacles;
    std::size_t pickups;
    math::Vec3 eye;
    std::uint32_t seed;

    friend bool operator==(const Frozen&, const Frozen&) = default;
};

Frozen freeze(const Game& game) {
    return Frozen{.distance = game.distance(),
                  .runTime = game.runTime(),
                  .speed = game.speed(),
                  .player = game.player().position(),
                  .lane = game.player().lane(),
                  .score = game.score(),
                  .obstacles = game.obstacles().liveCount(),
                  .pickups = game.collectibles().liveCount(),
                  .eye = game.camera().position,
                  .seed = game.seed()};
}

} // namespace

TEST_CASE("Game starts on the menu with the first run loaded behind it", "[game][states][assets]") {
    fakegl::install();
    Game game = makeMenuGame(7);
    CHECK(game.state() == GameState::Menu);
    CHECK(game.seed() == 7);
    CHECK(game.distance() == 0.0F);
    CHECK(game.runTime() == 0.0F);
    CHECK(game.bestDistance() == 0);
    CHECK_FALSE(game.newBest());
    CHECK_FALSE(game.quitRequested());
    CHECK(game.obstacles().liveCount() > 0); // the run is laid out, only not started
    const Frozen loaded = freeze(game);

    SECTION("nothing runs while the menu is up, whatever the play input") {
        advance(game, 120, Input{.play = {.left = true, .jump = true}});
        advance(game, 120, Input{.play = {.right = true, .pause = true}});
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
        CHECK(game.player().state() == PlayerState::Grounded);
        CHECK_FALSE(game.quitRequested()); // pause is not back
    }
    SECTION("confirm starts that very run, and the press is not its first move") {
        // Space is confirm and jump at once, as main maps it.
        press(game, Input{.menu = {.confirm = true}, .play = {.right = true, .jump = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == loaded); // same seed, nothing moved yet
        CHECK(game.player().state() == PlayerState::Grounded);

        game.update(kDt, Input{});
        CHECK(game.distance() > 0.0F);
        CHECK(game.runTime() == kDt);
        CHECK(game.seed() == 7);
    }
    SECTION("back asks to quit and changes nothing else") {
        press(game, kQ);
        CHECK(game.quitRequested());
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
    }
    SECTION("Escape means nothing on the menu: Q is the way out") {
        advance(game, 10, kEscape);
        CHECK_FALSE(game.quitRequested());
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
    }
    SECTION("confirm wins over back in one step") {
        press(game, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
}

TEST_CASE("Pause freezes the run until confirm or Escape resumes it", "[game][states][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 45, Input{});
    game.update(kDt, Input{.play = {.jump = true}}); // paused in mid-air: the hard case
    advance(game, 5);
    REQUIRE(game.state() == GameState::Running);
    REQUIRE(game.player().state() == PlayerState::Airborne);
    const Frozen running = freeze(game);
    const float verticalSpeed = game.player().verticalSpeed();

    press(game, kEscape);
    REQUIRE(game.state() == GameState::Paused);
    CHECK(freeze(game) == running); // the step that pauses does not advance

    SECTION("nothing moves, whatever the play input, and the camera is still at any alpha") {
        advance(game, 240, Input{.play = {.left = true, .jump = true}});
        advance(game, 240, Input{.play = {.right = true, .pause = true}});
        CHECK(game.state() == GameState::Paused);
        CHECK(freeze(game) == running);
        CHECK(game.player().verticalSpeed() == verticalSpeed);
        CHECK(game.player().state() == PlayerState::Airborne);
        CHECK(game.camera(0.0F).position == game.camera(1.0F).position);
        CHECK(game.camera(0.5F).target == game.camera(1.0F).target);
    }
    SECTION("confirm resumes where it stopped, and the press is not a move") {
        press(game, Input{.menu = {.confirm = true}, .play = {.left = true, .jump = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == running);

        game.update(kDt, Input{});
        CHECK(game.distance() > running.distance);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(running.runTime + kDt), 1e-6));
        CHECK(game.player().lane() == running.lane);
        CHECK(game.seed() == running.seed);
    }
    SECTION("Escape resumes too: the key that paused the run takes it back") {
        press(game, kEscape);
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == running); // the step that resumes does not advance either
        CHECK_FALSE(game.quitRequested());

        game.update(kDt, Input{});
        CHECK(game.distance() > running.distance);
        CHECK(game.seed() == running.seed); // the same run, not the menu's next one

        press(game, kEscape); // and it pauses again: one press, one toggle
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("the run's pause key alone is not enough: the screen reads its own input") {
        // main sets both for Escape. A step that only carried the play half must not resume.
        // One step at a time: a toggle would hide behind an even count of them.
        for (int step = 0; step < 5; ++step) {
            game.update(kDt, Input{.play = {.pause = true}});
            CHECK(game.state() == GameState::Paused);
        }
    }
    SECTION("back asks to quit and changes nothing else; the abandoned run is no record") {
        press(game, kQ);
        CHECK(game.quitRequested());
        // Not a detour through the menu: the run is where it stopped until main leaves.
        CHECK(game.state() == GameState::Paused);
        CHECK(freeze(game) == running);
        CHECK(game.seed() == running.seed);
        CHECK(game.bestDistance() == 0);
        CHECK_FALSE(game.newBest());
    }
    SECTION("confirm wins over back in one step, as on the menu") {
        press(game, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("endRun ends a paused run too") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.bestDistance() == static_cast<int>(running.distance));
    }
}

TEST_CASE("One press is one transition: Escape toggles the pause, Q quits from every screen",
          "[game][states][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);

    SECTION("two presses from a run: Escape pauses, Q quits") {
        press(game, kEscape);
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
        press(game, kQ);
        CHECK(game.state() == GameState::Paused);
        CHECK(game.quitRequested());
    }
    SECTION("Q quits from a game over too: no screen leads back to the menu") {
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        press(game, kQ);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.quitRequested());
    }
    SECTION("the menu is where the game starts, and Q quits from it") {
        Game fresh = makeMenuGame(7);
        REQUIRE(fresh.state() == GameState::Menu);
        press(fresh, kQ);
        CHECK(fresh.quitRequested());
    }
    SECTION("Q means nothing in a run: a slip of the finger does not end it") {
        const float before = game.distance();
        advance(game, 10, kQ);
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
        CHECK(game.distance() > before); // and the run went on
    }
    SECTION("Escape twice toggles twice: paused and, once the pause is up, running again") {
        press(game, kEscape);
        CHECK(game.state() == GameState::Paused);
        press(game, kEscape);
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("a slow frame runs six steps on one press and still only pauses") {
        // Main's loop: the pending input goes to the first step and is cleared for the rest.
        Input pending = game::mergeInput(Input{}, kEscape);
        for (int step = 0; step < 6; ++step) {
            game.update(kDt, pending);
            pending = Input{};
        }
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("Space on a slow frame resumes once and does not run on into anything else") {
        press(game, kEscape);
        arrive(game); // the pause is up: its keys work
        Input pending = game::mergeInput(Input{}, kConfirm);
        const float before = game.distance();
        for (int step = 0; step < 6; ++step) {
            game.update(kDt, pending);
            pending = Input{};
        }
        CHECK(game.state() == GameState::Running);
        CHECK(game.distance() > before); // five of the six steps ran
    }
    SECTION("Escape in the orbit walk leaves the walk and nothing more") {
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const float before = game.distance();
        press(game, kEscape);
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Running); // not paused: one level up
        CHECK(game.distance() == before);
        CHECK_FALSE(game.quitRequested());

        press(game, kEscape);
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("Escape in the walk over a pause leaves the walk and does not resume the run") {
        press(game, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        press(game, kEscape); // one level up: out of the walk
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Paused);
        press(game, kEscape); // and only the next press resumes
        CHECK(game.state() == GameState::Running);
    }
    SECTION("the orbit walk works over the menu and over a pause, and Space there is no start") {
        press(game, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        advance(game, 10, kConfirm); // Space is the wireframe toggle while inspecting
        advance(game, 10, kQ);       // and Q is nothing there: the walk does not quit the game
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
        game.update(kDt, Input{.toggleInspect = true});
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Paused);
    }
}

TEST_CASE("Game over: confirm retries with the next seed, back asks to quit",
          "[game][states][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);
    game.endRun();
    REQUIRE(game.state() == GameState::GameOver);
    const float reached = game.distance();

    SECTION("left, right, jump and pause mean nothing") {
        advance(game, 60, Input{.play = {.left = true, .jump = true, .pause = true}});
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.distance() == reached);
        CHECK(game.seed() == 7);
    }
    SECTION("Escape means nothing either: Q is the way out") {
        advance(game, 10, kEscape);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.seed() == 7);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("confirm starts the next seed at once") {
        press(game, kConfirm);
        CHECK(game.state() == GameState::Running);
        CHECK(game.seed() == 8);
        CHECK(game.distance() == 0.0F);
        CHECK_FALSE(game.newBest());
    }
    SECTION("back asks to quit and changes nothing else; the finished run counts") {
        press(game, kQ);
        CHECK(game.quitRequested());
        // Not a detour through the menu: the screen stays as it is until main leaves.
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.seed() == 7);
        CHECK(game.distance() == reached);
        CHECK(game.bestDistance() == static_cast<int>(reached));
    }
    SECTION("confirm wins over back in one step") {
        press(game, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(game.seed() == 8);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("endRun again is a no-op") {
        const int best = game.bestDistance();
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.bestDistance() == best);
    }
}

TEST_CASE("The best distance rises on game over only, in whole metres", "[game][states][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true);
    advance(game, 120);
    const int reached = static_cast<int>(game.distance());
    REQUIRE(reached > 5);
    CHECK(game.bestDistance() == 0); // not while the run is on
    CHECK_FALSE(game.newBest());

    SECTION("the first finished run is a new best") {
        game.endRun();
        CHECK(game.bestDistance() == reached);
        CHECK(game.newBest());

        SECTION("a shorter run after it leaves the best and is no record") {
            press(game, kConfirm);
            CHECK_FALSE(game.newBest()); // cleared by the start
            CHECK(game.bestDistance() == reached);
            advance(game, 30);
            game.endRun();
            CHECK(game.bestDistance() == reached);
            CHECK_FALSE(game.newBest());
        }
        SECTION("a longer run raises it") {
            press(game, kConfirm);
            advance(game, 240);
            const int farther = static_cast<int>(game.distance());
            REQUIRE(farther > reached);
            game.endRun();
            CHECK(game.bestDistance() == farther);
            CHECK(game.newBest());
        }
        SECTION("the best outlives a retry") {
            press(game, kConfirm);
            CHECK(game.state() == GameState::Running);
            CHECK(game.bestDistance() == reached);
        }
    }
    SECTION("a run that only equals the best in whole metres is no record") {
        game.setBestDistance(reached);
        game.endRun();
        CHECK(game.bestDistance() == reached);
        CHECK_FALSE(game.newBest());
    }
    SECTION("a best loaded by main is what a run has to beat") {
        game.setBestDistance(reached + 1);
        game.endRun();
        CHECK(game.bestDistance() == reached + 1);
        CHECK_FALSE(game.newBest());
    }
    SECTION("setBestDistance clamps to the most the game counts, which the screens can show") {
        game.setBestDistance(-5);
        CHECK(game.bestDistance() == 0);
        game.setBestDistance(2'000'000'000);
        CHECK(game.bestDistance() == Game::kMaxMeters);
        game.setBestDistance(Game::kMaxMeters);
        CHECK(game.bestDistance() == Game::kMaxMeters); // the cap itself is kept
        // The cap is the game's own; the screens have theirs, and it is no smaller.
        STATIC_CHECK(Game::kMaxMeters == 999'999'999);
        STATIC_CHECK(Game::kMaxMeters <= game::screens::kMaxNumber);
    }
    SECTION("endRun on the menu is a no-op: there is no run to end") {
        Game waiting = makeMenuGame(7);
        waiting.endRun();
        CHECK(waiting.state() == GameState::Menu);
        CHECK(waiting.bestDistance() == 0);
        CHECK_FALSE(waiting.newBest());
    }
}

TEST_CASE("Each state draws its screen over its own background", "[game][states][assets]") {
    namespace screens = game::screens;
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeMenuGame(7);
    const GameView view = makeView(game);
    // Two frames: render() names the state's clear color and the next beginFrame clears with it.
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        return renderer.endFrame();
    };
    // M4.17c: a screen is interface quads, not glyph meshes. Every screen has eight shapes
    // (the panel's two parts, the separator's two, two buttons, two key chips) and one quad per
    // inked character of its text. The run hud, interface quads too (M4.17d), is the run's alone.
    constexpr int kShapes = 8;
    const int menuText = kShapes + inked(screens::kTitleLead) + inked(screens::kTitleTail) +
                         inked(screens::kEdition) + inked(screens::kStart) + inked(screens::kQuit) +
                         inked(screens::kConfirmKey) + inked(screens::kBackKey);
    const int keys = inked(screens::kConfirmKey) + inked(screens::kBackKey);
    const auto numbers = [&](int meters, int coins) {
        std::array<char, screens::kMaxNumberText> buffer{};
        return inked(screens::kDistanceLabel) + inked(screens::metersText(buffer, meters)) +
               inked(screens::kCoinsLabel) + inked(screens::groupedNumber(buffer, coins));
    };
    // M4.18c: every screen has Mint's corner too, with the line the narrator picked for it:
    // speechQuads counts it for the game as it stands.
    const auto pauseText = [&](int meters, int coins) {
        return kShapes + inked(screens::kPaused) + numbers(meters, coins) +
               inked(screens::kResume) + inked(screens::kQuit) + keys + speechQuads(game);
    };
    const auto overText = [&](int meters, int coins) {
        return kShapes + inked(screens::kGameOver) + numbers(meters, coins) +
               inked(screens::kRetry) + inked(screens::kQuit) + keys + speechQuads(game);
    };

    SECTION("menu: the title and the buttons, no meter, the best once there is one") {
        const FrameStats first = frame();
        REQUIRE(game.speech() != nullptr);                    // the menu's line
        CHECK(first.uiQuads == menuText + speechQuads(game)); // to the quad: no run hud
        CHECK(first.submitted > 9);                           // the loaded run is the backdrop
        CHECK(g.lastClearColor == g.lastSkyHorizon);
        CHECK(g.lastFogColor == g.lastSkyHorizon);

        game.setBestDistance(1234);
        const FrameStats best = frame();
        CHECK(best.uiQuads ==
              menuText + inked(screens::kBestLabel) + inked("1,234 m") + speechQuads(game));
    }
    SECTION("running: the run hud alone, and no screen") {
        press(game, kConfirm);
        arrive(game); // the menu has slid out
        const FrameStats stats = frame();
        CHECK(stats.uiQuads == runHudQuads(game) + speechQuads(game));
        CHECK(g.lastClearColor == game::skyAt(game.timeOfDay()).colors.horizon);
    }
    SECTION("paused: the pause screen with the run's numbers, and the run hud gone") {
        press(game, kConfirm);
        advance(game, 120); // 2 s: 16 m, still on the obstacle-free start
        press(game, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        // Two digits of distance and one of coins: a screen that showed either number in the
        // other's place would draw a different count of quads.
        REQUIRE(static_cast<int>(game.distance()) >= 10);
        REQUIRE(game.score() < 10);
        arrive(game); // the run hud has slid out, the panel in
        const FrameStats stats = frame();
        // To the quad: the panel shows the same numbers, so the run hud is gone.
        CHECK(stats.uiQuads == pauseText(static_cast<int>(game.distance()), game.score()));
        CHECK(g.lastClearColor == g.lastSkyHorizon);
    }
    SECTION("game over with a record: the distance, the coins and NEW BEST") {
        press(game, kConfirm);
        advance(game, 30);
        game.endRun();
        REQUIRE(game.newBest());
        arrive(game);
        const FrameStats stats = frame();
        CHECK(stats.uiQuads ==
              overText(static_cast<int>(game.distance()), game.score()) + inked(screens::kNewBest));
        CHECK(g.lastClearColor == g.lastSkyHorizon);
    }
    SECTION("game over without one: the distance, the coins and the best to beat") {
        game.setBestDistance(5000);
        press(game, kConfirm);
        advance(game, 30);
        game.endRun();
        REQUIRE_FALSE(game.newBest());
        arrive(game);
        const FrameStats stats = frame();
        CHECK(stats.uiQuads == overText(static_cast<int>(game.distance()), game.score()) +
                                   inked(screens::kBestPrefix) + inked("5,000 m"));
    }
    SECTION("the orbit walk hides the screen and keeps the run hud") {
        press(game, kConfirm);
        advance(game, 30);
        press(game, kEscape);
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const FrameStats stats = frame();
        // The hud alone: the walk hides Mint's corner with the screen, though she has a line.
        REQUIRE(game.speech() != nullptr);
        CHECK(stats.uiQuads == runHudQuads(game));
        // The walk sees the sky as the run does.
        CHECK(g.lastSkyHorizon == game::skyAt(game.timeOfDay()).colors.horizon);
    }
    SECTION("no screen dims the daylight: every state uploads the run's zone values") {
        // M4.6b: the post pass darkens the picture. Every slot's zone carries its daylight
        // level and nothing else: z of the uploaded triple.
        const auto zonesAreTheDaylight = [&] {
            (void)frame();
            REQUIRE(g.brightnessZoneUpload == game::Track::kChunkCount);
            for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
                const math::Vec3 zone = g.brightnessZones[i];
                const game::PlacedChunk* slot = game.track().chunkAt(zone.x);
                REQUIRE(slot != nullptr);
                const float level = game::daylightLevel(slot->prefab->daylightFactor,
                                                        lightAt(game, shippedTuning().light));
                if (zone.z != level) {
                    return false;
                }
            }
            return true;
        };
        CHECK(zonesAreTheDaylight()); // menu
        press(game, kConfirm);
        CHECK(zonesAreTheDaylight()); // running
        advance(game, 30);
        press(game, kEscape);
        CHECK(zonesAreTheDaylight()); // paused
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(zonesAreTheDaylight()); // the orbit walk
        game.update(kDt, Input{.toggleInspect = true});
        game.endRun();
        CHECK(zonesAreTheDaylight()); // game over
    }
    SECTION("no state's frame allocates in the game") {
        const auto renderAllocations = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            const std::size_t before = g_allocations;
            view.render(game, renderer);
            const std::size_t allocations = g_allocations - before;
            (void)renderer.endFrame();
            return allocations;
        };
        (void)frame(); // the first frame may grow the draw lists
        game.setBestDistance(77);
        CHECK(renderAllocations() == 0); // menu
        press(game, kConfirm);
        advance(game, 30);
        press(game, kEscape);
        CHECK(renderAllocations() == 0); // paused
        game.endRun();
        CHECK(renderAllocations() == 0); // game over
    }
}
