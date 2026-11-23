// M4.25: a change of screen is not a cut, and while it runs the screen's keys do nothing.
// (a) The transition: where the game came from and how far the change has come, the wait for
// the fall on game over, and the keys: confirm, back and resume are dropped until the screen
// has arrived, the run's own keys never are. That is the crash cooldown: a jump pressed a
// moment too late retries nothing. (b) The look is the two states' blended by the transition.
// (c) The interface slides: the panel in from the left, the run hud up and out, the screen
// that goes the other way, and Mint's corner stays where it is.

#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/renderer.hpp"
#include "engine/render/scene.hpp"
#include "game/game.hpp"
#include "game/play/input.hpp"
#include "game/play/player.hpp"
#include "game/rig/runner.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/view/screens.hpp"
#include "support/assets.hpp"
#include "support/fake_gl.hpp"
#include "support/game_harness.hpp"
#include "support/ui_capture.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

using assets::makeRenderer;
using engine::PostSettings;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::GameView;
using game::Input;
using game::PlayerState;
using game::RunnerRig;
using harness::arrive;
using harness::kConfirm;
using harness::kEscape;
using harness::makeGame;
using harness::makeMenuGame;
using harness::makeView;
using uicapture::Quad;
namespace screens = game::screens;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step
constexpr Input kQ{.menu = {.back = true}};
// Space as main maps it: the screen's confirm and the run's jump at once.
constexpr Input kSpace{.menu = {.confirm = true}, .play = {.jump = true}};
// Every key of a screen at once.
constexpr Input kEveryScreenKey{.menu = {.confirm = true, .back = true, .resume = true}};

// Steps of no input until the screen's keys work; -1 if they never do.
int stepsUntilReady(Game& game) {
    for (int steps = 0; steps < 120 * 5; ++steps) {
        if (game.screenReady()) {
            return steps;
        }
        game.update(kStep, Input{});
    }
    return -1;
}

// Steps with `input` on every one until it does something: the state changes or the game asks
// to quit. The count includes the step that did it; -1 if none did in five seconds.
int stepsUntilItActs(Game& game, const Input& input) {
    const GameState state = game.state();
    for (int steps = 1; steps <= 120 * 5; ++steps) {
        game.update(kStep, input);
        if (game.state() != state || game.quitRequested()) {
            return steps;
        }
    }
    return -1;
}

// A game a second into its run: the menu's way out is over.
Game running(std::uint32_t seed = 7) {
    Game game = makeGame(seed);
    for (int step = 0; step < 120; ++step) {
        game.update(kStep, Input{});
    }
    return game;
}

bool sameLook(const PostSettings& a, const PostSettings& b) {
    return a.vignette == b.vignette && a.saturation == b.saturation && a.contrast == b.contrast &&
           a.tint == b.tint && a.outline == b.outline && a.outlineStart == b.outlineStart &&
           a.outlineEnd == b.outlineEnd;
}

// The post settings the last frame uploaded.
PostSettings uploaded() {
    const fakegl::State& g = fakegl::g;
    return {.vignette = g.lastVignette,
            .saturation = g.lastSaturation,
            .contrast = g.lastContrast,
            .tint = g.lastTint,
            .outline = g.lastOutline,
            .outlineStart = g.lastOutlineStart,
            .outlineEnd = g.lastOutlineEnd};
}

// A game with a renderer and a view: one frame drawn, its interface quads read back.
struct Stage {
    Renderer renderer;
    Game game;
    GameView view;

    explicit Stage(Game from)
        : renderer{makeRenderer()}, game{std::move(from)}, view{makeView(game)} {}

    // Draws a frame; returns its interface quads in submit order. Mesh draws are recorded too,
    // with a source no quad has, and dropped.
    std::vector<Quad> frame() {
        uicapture::quads.clear();
        uicapture::current = Quad{};
        renderer.beginFrame(1600, 900, game.camera());
        view.render(game, renderer);
        (void)renderer.endFrame();
        std::vector<Quad> quads;
        for (const Quad& quad : uicapture::quads) {
            if (quad.shape() || quad.glyph() || quad.picture()) {
                quads.push_back(quad);
            }
        }
        return quads;
    }
};

// The solid part of a screen's panel among `quads`: as tall as the canvas. Null without one.
const Quad* panelOf(const std::vector<Quad>& quads) {
    const auto found = std::ranges::find_if(quads, [](const Quad& quad) {
        return quad.shape() && quad.rect[3] == Renderer::kCanvasHeight &&
               std::fabs(quad.rect[2] - (screens::kPanelSolid + screens::kPanelOverlap)) < 1e-3F;
    });
    return found == quads.end() ? nullptr : &*found;
}

// The run hud's plate among `quads`: the shape as high as the plate. Null without one.
const Quad* plateOf(const std::vector<Quad>& quads) {
    const auto found = std::ranges::find_if(quads, [](const Quad& quad) {
        return quad.shape() && std::fabs(quad.rect[3] - screens::kRunPlateHeight) < 1e-3F &&
               quad.rect[2] >= screens::kRunPlateWidth - 1e-3F;
    });
    return found == quads.end() ? nullptr : &*found;
}

// Mint's face among `quads`: the one picture. Null while she is silent.
const Quad* faceOf(const std::vector<Quad>& quads) {
    const auto found = std::ranges::find_if(quads, [](const Quad& q) { return q.picture(); });
    return found == quads.end() ? nullptr : &*found;
}

// The three looks as shipped: the run's from the tuning's defaults (M4.6d), and the two screens'
// with the run's outline.
constexpr PostSettings kRunPost = game::GameTuning{}.post;
const PostSettings kPauseLook = GameView::postOf(GameState::Paused, kRunPost);
const PostSettings kOverLook = GameView::postOf(GameState::GameOver, kRunPost);

// Where the plate rests: its bottom edge.
constexpr float kPlateRest = Renderer::kCanvasHeight - screens::kRunTop - screens::kRunPlateHeight;

} // namespace

// ------------------------------------------------------------------ (a) the transition
TEST_CASE("Game: a fresh game has arrived, and a change of state begins a transition",
          "[game][transitions][assets]") {
    fakegl::install();

    SECTION("on the menu at the start nothing is on its way: the keys work at once") {
        const Game game = makeMenuGame(7);
        CHECK(game.state() == GameState::Menu);
        CHECK(game.previousState() == GameState::Menu);
        CHECK(game.transition() == 1.0F);
        CHECK(game.screenReady());
    }
    SECTION("the step that starts the run begins the change: from the menu, at 0") {
        const Game game = makeGame(7);
        CHECK(game.state() == GameState::Running);
        CHECK(game.previousState() == GameState::Menu);
        CHECK(game.transition() == 0.0F);
        CHECK_FALSE(game.screenReady());
    }
    SECTION("it moves evenly and arrives after kScreenTime, then stays") {
        Game game = makeGame(7);
        const int all = static_cast<int>(std::lround(Game::kScreenTime / kStep));
        for (int step = 0; step < all / 2; ++step) {
            game.update(kStep, Input{});
        }
        CHECK(game.transition() == Catch::Approx(0.5F).margin(0.02));
        CHECK_FALSE(game.screenReady());
        CHECK(stepsUntilReady(game) == Catch::Approx(all - (all / 2)).margin(1));
        CHECK(game.transition() == 1.0F);
        game.update(1.0F, Input{});
        CHECK(game.transition() == 1.0F);
    }
    SECTION("a step of no time moves nothing") {
        Game game = makeGame(7);
        for (int step = 0; step < 100; ++step) {
            game.update(0.0F, Input{});
        }
        CHECK(game.transition() == 0.0F);
    }
    SECTION("each change names where it came from") {
        Game game = running();
        game.update(kStep, kEscape);
        CHECK(game.state() == GameState::Paused);
        CHECK(game.previousState() == GameState::Running);
        arrive(game);
        game.update(kStep, kConfirm);
        CHECK(game.state() == GameState::Running);
        CHECK(game.previousState() == GameState::Paused);
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.previousState() == GameState::Running);
        arrive(game);
        game.update(kStep, kConfirm);
        CHECK(game.state() == GameState::Running);
        CHECK(game.previousState() == GameState::GameOver);
        CHECK(game.transition() == 0.0F);
    }
}

TEST_CASE("Game: a screen's keys are dropped until the screen has arrived",
          "[game][transitions][assets]") {
    fakegl::install();
    Game game = running();
    const std::uint32_t seed = game.seed();

    SECTION("on a pause, a key on every step does nothing until the screen is up") {
        game.update(kStep, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        REQUIRE_FALSE(game.screenReady());
        // Confirm, back and resume together: confirm wins, but not before kScreenTime.
        const int steps = stepsUntilItActs(game, kEveryScreenKey);
        CHECK(steps == Catch::Approx(Game::kScreenTime / kStep).margin(2));
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("the same for Q alone: no quit until the pause is up") {
        game.update(kStep, kEscape);
        const int steps = stepsUntilItActs(game, kQ);
        CHECK(steps == Catch::Approx(Game::kScreenTime / kStep).margin(2));
        CHECK(game.quitRequested());
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("a press on the way is dropped: with no key after it, the pause stays") {
        game.update(kStep, kEscape);
        for (int step = 0; step < 10; ++step) {
            game.update(kStep, kEveryScreenKey);
        }
        REQUIRE_FALSE(game.screenReady());
        arrive(game);
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
        game.update(kStep, kEscape); // and the first press after it resumes
        CHECK(game.state() == GameState::Running);
    }
    SECTION("Escape twice in two steps pauses once: the second is dropped, not kept") {
        game.update(kStep, kEscape);
        game.update(kStep, kEscape);
        CHECK(game.state() == GameState::Paused);
        arrive(game);
        CHECK(game.state() == GameState::Paused); // the dropped press did not fire late
    }
    SECTION("the run's keys are never dropped: a jump on the step after a resume jumps") {
        game.update(kStep, kEscape);
        arrive(game);
        game.update(kStep, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        REQUIRE_FALSE(game.screenReady());
        game.update(kStep, Input{.play = {.jump = true}});
        CHECK(game.player().state() == PlayerState::Airborne);
    }
    SECTION("and Escape in a run pauses even while the hud is still sliding in") {
        game.update(kStep, kEscape);
        arrive(game);
        game.update(kStep, kConfirm);
        game.update(kStep, Input{});
        REQUIRE_FALSE(game.screenReady());
        game.update(kStep, kEscape);
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("on the menu after a start nothing of this applies: the run has its own keys") {
        Game fresh = makeMenuGame(7);
        fresh.update(kStep, kConfirm);
        CHECK(fresh.state() == GameState::Running);
        CHECK(fresh.seed() == seed);
    }
}

TEST_CASE("Game: a change back before the first has arrived goes on from where it stood",
          "[game][transitions][assets]") {
    fakegl::install();
    Game game = running();
    game.update(kStep, kEscape);
    arrive(game);
    game.update(kStep, kConfirm); // resumed: the pause is on its way out
    for (int step = 0; step < 9; ++step) {
        game.update(kStep, Input{});
    }
    const float out = game.transition();
    REQUIRE(out > 0.2F);
    REQUIRE(out < 0.5F);

    game.update(kStep, kEscape); // paused again, with the panel still part of the way in
    REQUIRE(game.state() == GameState::Paused);
    CHECK(game.previousState() == GameState::Running);
    // The step that pauses moved it on first, then turned it round.
    CHECK(game.transition() ==
          Catch::Approx(1.0F - out - (kStep / Game::kScreenTime)).margin(1e-4));
    CHECK(game.transition() > 0.5F);
    // And it arrives sooner than a pause from a settled run.
    CHECK(stepsUntilReady(game) < static_cast<int>(0.6F * Game::kScreenTime / kStep));
}

TEST_CASE("Game over: the screen waits for the fall, and a late press retries nothing",
          "[game][transitions][assets]") {
    fakegl::install();
    Game game = running();
    const std::uint32_t seed = game.seed();
    const float seat = RunnerRig::kSeatTime;

    SECTION("the transition stays at 0 until the runner's seat has landed") {
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        int waited = 0;
        while (game.transition() == 0.0F && waited < 120 * 5) {
            game.update(kStep, Input{});
            ++waited;
        }
        CHECK(static_cast<float>(waited) * kStep == Catch::Approx(seat).margin(3.0F * kStep));
        CHECK(game.runnerRig().fallTime() >= seat - (2.0F * kStep));
    }
    SECTION("Space on every step of a game over starts one run, and not before the screen") {
        game.endRun();
        const int steps = stepsUntilItActs(game, kSpace);
        REQUIRE(steps > 0);
        CHECK(static_cast<float>(steps) * kStep ==
              Catch::Approx(seat + Game::kScreenTime).margin(4.0F * kStep));
        CHECK(game.state() == GameState::Running);
        CHECK(game.seed() == seed + 1);
        // Space on every step of the new run is a jump there, never another retry: one run,
        // not two.
        for (int step = 0; step < 120; ++step) {
            game.update(kStep, kSpace);
        }
        CHECK(game.seed() == seed + 1);
    }
    SECTION("a late jump is dropped for good: Space in the first moments, then no key") {
        game.endRun();
        for (int step = 0; step < 30; ++step) { // a quarter second of pressing too late
            game.update(kStep, kSpace);
        }
        REQUIRE(game.state() == GameState::GameOver);
        arrive(game);
        for (int step = 0; step < 120; ++step) {
            game.update(kStep, Input{});
        }
        CHECK(game.state() == GameState::GameOver); // the screen is seen: nothing fired late
        CHECK(game.seed() == seed);
        game.update(kStep, kSpace);
        CHECK(game.state() == GameState::Running); // and the press meant for it retries
        CHECK(game.seed() == seed + 1);
    }
    SECTION("Q on every step of it quits once the screen is up, and not before") {
        game.endRun();
        const int steps = stepsUntilItActs(game, kQ);
        CHECK(static_cast<float>(steps) * kStep ==
              Catch::Approx(seat + Game::kScreenTime).margin(4.0F * kStep));
        CHECK(game.quitRequested());
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("a crash in the air waits for the landing first: longer than one on the ground") {
        Game ground = running();
        ground.endRun();
        const int onGround = stepsUntilItActs(ground, kSpace);

        game.update(kStep, Input{.play = {.jump = true}});
        for (int step = 0; step < 30; ++step) { // a quarter second up: near the top of the jump
            game.update(kStep, Input{});
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        game.endRun();
        const int inAir = stepsUntilItActs(game, kSpace);
        REQUIRE(onGround > 0);
        REQUIRE(inAir > 0);
        // The fall's clock runs to its recoil and waits there for the landing: from the top
        // of a jump that is some 0.07 s more.
        CHECK(inAir > onGround + 5);
        CHECK(game.seed() == seed + 1); // and then it retried, once
    }
    SECTION("ending a paused run waits the same way") {
        game.update(kStep, kEscape);
        arrive(game);
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        CHECK(game.previousState() == GameState::Paused);
        CHECK(stepsUntilItActs(game, kSpace) > static_cast<int>(seat / kStep) - 3);
        CHECK(game.seed() == seed + 1);
    }
}

TEST_CASE("Game: the transition goes on under the orbit walk", "[game][transitions][assets]") {
    fakegl::install();
    Game game = running();
    game.update(kStep, kEscape);
    game.update(kStep, Input{.toggleInspect = true});
    REQUIRE(game.inspector().active());
    for (int step = 0; step < 40; ++step) {
        game.update(kStep, Input{});
    }
    CHECK(game.screenReady());   // the pause is up by the time the walk is left
    game.update(kStep, kEscape); // out of the walk
    REQUIRE_FALSE(game.inspector().active());
    CHECK(game.state() == GameState::Paused);
    game.update(kStep, kEscape); // and the next one resumes at once
    CHECK(game.state() == GameState::Running);
}

// ------------------------------------------------------------------ (b) the look
TEST_CASE("GameView: the look is the two states' blended by the transition",
          "[game][transitions][view][assets]") {
    uicapture::install();
    Stage stage{running()};
    Game& game = stage.game;

    // On every step of a change the frame's settings are the mix the view promises, and
    // strictly between the two looks on the way.
    const auto follows = [&](const PostSettings& from, const PostSettings& to) {
        bool exact = true;
        int between = 0;
        for (int step = 0; step < 120 * 3 && !game.screenReady(); ++step) {
            (void)stage.frame();
            const float eased = math::smoothstep(game.transition());
            exact = exact && sameLook(uploaded(), engine::mix(from, to, eased));
            const float v = uploaded().vignette;
            between += (v > std::min(from.vignette, to.vignette) &&
                        v < std::max(from.vignette, to.vignette))
                           ? 1
                           : 0;
            game.update(kStep, Input{});
        }
        (void)stage.frame();
        return exact && between > 10 && sameLook(uploaded(), to);
    };

    SECTION("the three looks differ, or there would be nothing to see") {
        STATIC_CHECK(kRunPost.vignette != GameView::kPausePost.vignette);
        STATIC_CHECK(kRunPost.vignette != GameView::kGameOverPost.vignette);
    }
    SECTION("pause and resume") {
        game.update(kStep, kEscape);
        (void)stage.frame();
        CHECK(sameLook(uploaded(), kRunPost)); // the step of the change: still the run's
        CHECK(follows(kRunPost, kPauseLook));
        game.update(kStep, kConfirm);
        CHECK(follows(kPauseLook, kRunPost));
    }
    SECTION("game over, after the fall, and the retry") {
        game.endRun();
        // During the fall the look is the run's: the screen has not begun to come.
        for (int step = 0; step < 20; ++step) {
            game.update(kStep, Input{});
        }
        REQUIRE(game.transition() == 0.0F);
        (void)stage.frame();
        CHECK(sameLook(uploaded(), kRunPost));
        CHECK(follows(kRunPost, kOverLook));
        game.update(kStep, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        CHECK(follows(kOverLook, kRunPost));
    }
    SECTION("the orbit walk snaps to no post at all, whatever is on its way") {
        game.update(kStep, kEscape);
        game.update(kStep, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        (void)stage.frame();
        CHECK(sameLook(uploaded(), PostSettings{}));
    }
}

// ------------------------------------------------------------------ (c) the interface
TEST_CASE("GameView: a screen's panel slides in from the left and the run hud goes up and out",
          "[game][transitions][view][assets]") {
    uicapture::install();
    Stage stage{running()};
    Game& game = stage.game;

    SECTION("settled in a run: the hud at rest, no panel") {
        const std::vector<Quad> quads = stage.frame();
        REQUIRE(plateOf(quads) != nullptr);
        CHECK(plateOf(quads)->bottom() == Catch::Approx(kPlateRest));
        CHECK(panelOf(quads) == nullptr);
    }
    SECTION("the step that pauses: the panel is all the way out, the hud still at rest") {
        game.update(kStep, kEscape);
        const std::vector<Quad> quads = stage.frame();
        REQUIRE(panelOf(quads) != nullptr);
        REQUIRE(plateOf(quads) != nullptr);
        CHECK(panelOf(quads)->left() == Catch::Approx(-screens::kPanelSlide));
        CHECK(panelOf(quads)->right() < 0.0F); // nothing of it on the canvas yet
        CHECK(plateOf(quads)->bottom() == Catch::Approx(kPlateRest));
    }
    SECTION("on the way the panel only moves right and the hud only up, both between the ends") {
        game.update(kStep, kEscape);
        float panelBefore = -screens::kPanelSlide - 1.0F;
        float plateBefore = kPlateRest - 1.0F;
        int between = 0;
        bool oneWay = true;
        for (int step = 0; step < 120 && !game.screenReady(); ++step) {
            const std::vector<Quad> quads = stage.frame();
            REQUIRE(panelOf(quads) != nullptr);
            REQUIRE(plateOf(quads) != nullptr);
            const float panel = panelOf(quads)->left();
            const float plate = plateOf(quads)->bottom();
            oneWay = oneWay && panel >= panelBefore && plate >= plateBefore;
            between += (panel > -screens::kPanelSlide && panel < 0.0F) ? 1 : 0;
            panelBefore = panel;
            plateBefore = plate;
            game.update(kStep, Input{});
        }
        CHECK(oneWay);
        CHECK(between > 10);
        // Arrived: the panel at the canvas' left edge, and the hud gone, not parked off it.
        const std::vector<Quad> quads = stage.frame();
        REQUIRE(panelOf(quads) != nullptr);
        CHECK(panelOf(quads)->left() == 0.0F);
        CHECK(plateOf(quads) == nullptr);
    }
    SECTION("everything of a screen moves by the one offset: the fade and a button with it") {
        // Three quads of the pause that nothing else draws: the panel's solid part, its fade
        // and a button's plate.
        const auto leftOf = [](const std::vector<Quad>& quads, float width, float height) {
            const auto found = std::ranges::find_if(quads, [&](const Quad& quad) {
                return quad.shape() && std::fabs(quad.rect[2] - width) < 1e-3F &&
                       std::fabs(quad.rect[3] - height) < 1e-3F;
            });
            return found == quads.end() ? 1.0e9F : found->left();
        };
        const float high = Renderer::kCanvasHeight;
        game.update(kStep, kEscape);
        arrive(game);
        const std::vector<Quad> rest = stage.frame();
        game.update(kStep, kConfirm); // resumed: the same screen, now on its way out
        for (int step = 0; step < 12; ++step) {
            game.update(kStep, Input{});
        }
        const std::vector<Quad> moving = stage.frame();
        REQUIRE(panelOf(rest) != nullptr);
        REQUIRE(panelOf(moving) != nullptr);
        const float shift = panelOf(moving)->left() - panelOf(rest)->left();
        CHECK(shift < -1.0F);
        CHECK(leftOf(rest, screens::kPanelFade, high) == Catch::Approx(screens::kPanelSolid));
        CHECK(leftOf(moving, screens::kPanelFade, high) ==
              Catch::Approx(screens::kPanelSolid + shift));
        CHECK(leftOf(rest, screens::kButtonSize.x, screens::kButtonSize.y) ==
              Catch::Approx(screens::kButtonX));
        CHECK(leftOf(moving, screens::kButtonSize.x, screens::kButtonSize.y) ==
              Catch::Approx(screens::kButtonX + shift));
    }
    SECTION("resume: the panel goes out to the left while the hud comes down") {
        game.update(kStep, kEscape);
        arrive(game);
        game.update(kStep, kConfirm);
        for (int step = 0; step < 15; ++step) {
            game.update(kStep, Input{});
        }
        const std::vector<Quad> quads = stage.frame();
        REQUIRE(panelOf(quads) != nullptr);
        REQUIRE(plateOf(quads) != nullptr);
        CHECK(panelOf(quads)->left() < 0.0F);
        CHECK(panelOf(quads)->left() > -screens::kPanelSlide);
        CHECK(plateOf(quads)->bottom() > kPlateRest);
        CHECK(plateOf(quads)->bottom() < kPlateRest + screens::kRunSlide);
        arrive(game);
        const std::vector<Quad> settled = stage.frame();
        CHECK(panelOf(settled) == nullptr);
        REQUIRE(plateOf(settled) != nullptr);
        CHECK(plateOf(settled)->bottom() == Catch::Approx(kPlateRest));
    }
    SECTION("game over: the hud stays for the fall, then gives way to the panel") {
        game.endRun();
        for (int step = 0; step < 20; ++step) {
            game.update(kStep, Input{});
        }
        REQUIRE(game.transition() == 0.0F);
        const std::vector<Quad> falling = stage.frame();
        REQUIRE(plateOf(falling) != nullptr);
        CHECK(plateOf(falling)->bottom() == Catch::Approx(kPlateRest));
        REQUIRE(panelOf(falling) != nullptr);
        CHECK(panelOf(falling)->right() < 0.0F); // drawn, and off the canvas
        arrive(game);
        const std::vector<Quad> over = stage.frame();
        REQUIRE(panelOf(over) != nullptr);
        CHECK(panelOf(over)->left() == 0.0F);
        CHECK(plateOf(over) == nullptr);
    }
    SECTION("a retry is the one cut: no panel on the step after it") {
        game.endRun();
        arrive(game);
        game.update(kStep, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        const std::vector<Quad> quads = stage.frame();
        CHECK(panelOf(quads) == nullptr);
        REQUIRE(plateOf(quads) != nullptr);
        CHECK(plateOf(quads)->bottom() == Catch::Approx(kPlateRest + screens::kRunSlide));
    }
    SECTION("Mint's corner does not slide: her face is where it is at both ends and between") {
        game.update(kStep, kEscape); // the pause's line is up from this step on
        // Each face is looked up once: GCC 12 at -O2 sees a second faceOf return nullptr.
        const std::vector<Quad> first = stage.frame();
        const Quad* firstFace = faceOf(first);
        REQUIRE(firstFace != nullptr);
        const float left = firstFace->left();
        const float bottom = firstFace->bottom();
        CHECK(left == Catch::Approx(screens::kFaceLeft));
        bool still = true;
        for (int step = 0; step < 60; ++step) {
            game.update(kStep, Input{});
            const std::vector<Quad> quads = stage.frame();
            const Quad* face = faceOf(quads);
            still = still && face != nullptr && face->left() == left && face->bottom() == bottom;
        }
        CHECK(still);
    }
    SECTION("the orbit walk shows no slide: the hud at rest and no panel") {
        game.update(kStep, kEscape);
        game.update(kStep, Input{.toggleInspect = true});
        const std::vector<Quad> quads = stage.frame();
        CHECK(panelOf(quads) == nullptr);
        REQUIRE(plateOf(quads) != nullptr);
        CHECK(plateOf(quads)->bottom() == Catch::Approx(kPlateRest));
    }
}

TEST_CASE("GameView: the menu slides out when the first run starts",
          "[game][transitions][view][assets]") {
    uicapture::install();
    Stage stage{makeMenuGame(7)};
    Game& game = stage.game;

    const std::vector<Quad> menu = stage.frame();
    REQUIRE(panelOf(menu) != nullptr);
    CHECK(panelOf(menu)->left() == 0.0F); // a fresh game: the menu is simply there
    CHECK(plateOf(menu) == nullptr);

    game.update(kStep, kConfirm);
    for (int step = 0; step < 15; ++step) {
        game.update(kStep, Input{});
    }
    const std::vector<Quad> leaving = stage.frame();
    REQUIRE(panelOf(leaving) != nullptr);
    CHECK(panelOf(leaving)->left() < 0.0F);
    REQUIRE(plateOf(leaving) != nullptr);
    CHECK(plateOf(leaving)->bottom() > kPlateRest);
}
