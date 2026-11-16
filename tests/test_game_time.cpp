// M4.10b: game::Game, the day's clock: when the time of day moves, and the sky, the fog and the
// daylight that follow it, read back from support/fake_gl.hpp with the real assets/ copy. The run
// itself is in test_game.cpp.

#include "engine/render/renderer.hpp"
#include "game/game.hpp"
#include "game/play/input.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/world/chunk.hpp"
#include "game/world/daylight.hpp"
#include "game/world/sky.hpp"
#include "game/world/track.hpp"
#include "support/fake_gl.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>

using assets::makeRenderer;
using assets::shippedTuning;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::GameView;
using game::Input;
using harness::advance;
using harness::kConfirm;
using harness::kDt;
using harness::kEscape;
using harness::lightAt;
using harness::makeGame;
using harness::makeMenuGame;
using harness::makeView;

namespace {

using fakegl::g;

} // namespace

// ------------------------------------------------------------------ M4.6b: the sky
// M4.6b: a screen no longer tints the sky. The post pass darkens the finished picture instead
// (the post case in test_game_view.cpp), so the sky a screen uploads is the run's.
TEST_CASE("The sky is the clock's in every state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeMenuGame(7);
    const GameView view = makeView(game);
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
    };
    // The sky as skyAt gives it for the game's clock.
    const auto checkSky = [&] {
        frame();
        const engine::Sky sky = game::skyAt(game.timeOfDay()).colors;
        CHECK(g.lastSkyZenith == sky.zenith);
        CHECK(g.lastSkyHorizon == sky.horizon);
        CHECK(g.lastSkyGround == sky.ground);
    };

    SECTION("menu, run, pause, game over and the orbit walk: all three colors untouched") {
        checkSky(); // menu
        game.update(kDt, kConfirm);
        advance(game, 10);
        checkSky(); // running
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        checkSky();
        game.update(kDt, kConfirm);
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        checkSky();
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        checkSky();
    }
    SECTION("the fog and the clear color are the horizon, whatever the state") {
        for (int state = 0; state < 3; ++state) {
            if (state == 1) {
                game.update(kDt, kConfirm);
            }
            if (state == 2) {
                game.endRun();
            }
            frame();
            CHECK(g.lastFogColor == g.lastSkyHorizon);
            frame(); // the horizon render() names is what the next beginFrame clears with
            CHECK(g.lastClearColor == g.lastSkyHorizon);
        }
    }
    SECTION("the sky is drawn once a frame, first, with the depth test off") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        const int before = g.skyDraws;
        frame();
        frame();
        CHECK(g.skyDraws == before + 2);
        CHECK(g.skyDrawsWithDepthTest == 0);
        CHECK(g.skyDrawsAfterScene == 0);
        // Off again from the post pass to the frame's end; the next beginFrame turns it on
        // for the scene (M4.17d: the HUD pass that restored it is gone).
        CHECK_FALSE(g.depthTest);
    }
}

// ------------------------------------------------------------------ M4.10b: the day's clock
TEST_CASE("The time of day starts with the run and moves only while it runs",
          "[game][sky][assets]") {
    fakegl::install();
    const game::SkyTuning sky = shippedTuning().sky;
    REQUIRE(sky.dayLength > 0.0F);
    Game game = makeMenuGame(7);
    game.setGhost(true);
    CHECK(game.timeOfDay() == sky.startTime);

    SECTION("the menu holds the clock at the start time") {
        advance(game, 240);
        CHECK(game.timeOfDay() == sky.startTime);
    }
    SECTION("a run advances it by dt over the day length, step by step") {
        game.update(kDt, kConfirm);
        CHECK(game.timeOfDay() == sky.startTime); // the step that starts does not run
        advance(game, 600);                       // ten seconds
        CHECK_THAT(game.timeOfDay(),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(sky.startTime + (10.0F / sky.dayLength)), 1e-4));
        CHECK_THAT(
            game.timeOfDay(),
            Catch::Matchers::WithinAbs(
                static_cast<double>(sky.startTime + (game.runTime() / sky.dayLength)), 1e-4));
    }
    SECTION("pause, the orbit walk and game over all stop it") {
        game.update(kDt, kConfirm);
        advance(game, 120);
        const float reached = game.timeOfDay();
        REQUIRE(reached > sky.startTime);

        game.update(kDt, kEscape);
        advance(game, 120);
        CHECK(game.timeOfDay() == reached);
        game.update(kDt, kConfirm);
        game.update(kDt, Input{.toggleInspect = true});
        const float inspecting = game.timeOfDay();
        advance(game, 120);
        CHECK(game.timeOfDay() == inspecting);
        game.update(kDt, Input{.toggleInspect = true});
        game.endRun();
        const float over = game.timeOfDay();
        advance(game, 120);
        CHECK(game.timeOfDay() == over);
    }
    SECTION("every new run starts the day again: retry, restart() and the menu") {
        game.update(kDt, kConfirm);
        advance(game, 300);
        REQUIRE(game.timeOfDay() > sky.startTime);
        game.endRun();
        game.update(kDt, kConfirm);
        CHECK(game.timeOfDay() == sky.startTime);

        advance(game, 300);
        game.restart();
        CHECK(game.timeOfDay() == sky.startTime);
    }
    SECTION("applyTuning: the day length from the next step, the start time from the next run") {
        game.update(kDt, kConfirm);
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 2.0F, .startTime = 0.9F};
        game.applyTuning(tuning);
        CHECK(game.timeOfDay() == sky.startTime); // the run under way keeps its clock...
        advance(game, 60);                        // ...and runs it at the new pace: half a day
        float expected = sky.startTime + 0.5F;
        expected -= std::floor(expected);
        CHECK_THAT(game.timeOfDay(),
                   Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
        game.restart();
        CHECK(game.timeOfDay() == 0.9F);
    }
    SECTION("the clock wraps at midnight and never leaves [0, 1)") {
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 1.5F, .startTime = 0.95F};
        game.applyTuning(tuning);
        game.restart();
        float previous = game.timeOfDay();
        int wraps = 0;
        for (int i = 0; i < 600; ++i) { // ten seconds: more than six days
            game.update(kDt, Input{});
            const float now = game.timeOfDay();
            REQUIRE(now >= 0.0F);
            REQUIRE(now < 1.0F);
            wraps += now < previous ? 1 : 0;
            previous = now;
        }
        CHECK(wraps >= 6);
        CHECK(wraps <= 7);
    }
    SECTION("a day length of 0 stops the clock") {
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 0.0F, .startTime = 0.6F};
        game.applyTuning(tuning);
        game.restart();
        advance(game, 600);
        CHECK(game.timeOfDay() == 0.6F);
        CHECK(game.distance() > 50.0F); // the run itself went on
    }
}

TEST_CASE("The sky, the fog and the daylight move together through a day", "[game][sky][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    game::GameTuning tuning = shippedTuning();
    tuning.sky = game::SkyTuning{.dayLength = 12.0F, .startTime = 0.0F}; // a day in 12 s
    Game game = makeGame(7, tuning);
    const GameView view = makeView(game);
    game.setGhost(true);

    float darkestOpenSky = 1.0F;
    float brightestOpenSky = 0.0F;
    std::set<int> quarters;
    for (int tenth = 0; tenth < 120; ++tenth) { // one whole day, sampled ten times a second
        advance(game, 6);
        renderer.beginFrame(1280, 720, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();

        const game::SkyState sky = game::skyAt(game.timeOfDay());
        INFO("time of day " << game.timeOfDay());
        // One function call, three consumers: the sky pass, the fog, the zones.
        REQUIRE(g.lastSkyZenith == sky.colors.zenith);
        REQUIRE(g.lastSkyHorizon == sky.colors.horizon);
        REQUIRE(g.lastSkyGround == sky.colors.ground);
        REQUIRE(g.lastFogColor == sky.colors.horizon);

        const game::LightTuning now = lightAt(game, tuning.light);
        REQUIRE(now.outside == tuning.light.outside * sky.outside);
        for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
            const game::PlacedChunk* slot = game.track().chunkAt(g.brightnessZones[i].x);
            REQUIRE(slot != nullptr);
            REQUIRE(g.brightnessZones[i].z ==
                    game::daylightLevel(slot->prefab->daylightFactor, now));
            if (slot->prefab->daylightFactor == 1.0F) { // open sky: the outside level itself
                darkestOpenSky = std::min(darkestOpenSky, g.brightnessZones[i].z);
                brightestOpenSky = std::max(brightestOpenSky, g.brightnessZones[i].z);
            }
        }
        quarters.insert(static_cast<int>(game.timeOfDay() * 4.0F));
    }
    CHECK(quarters == std::set<int>{0, 1, 2, 3}); // night, morning, afternoon, evening
    // Open sky was seen near its darkest and near its brightest: the scene's light did move.
    CHECK(darkestOpenSky < 0.4F);
    CHECK(brightestOpenSky > 0.9F);
    CHECK(darkestOpenSky >= tuning.light.floor);
}
