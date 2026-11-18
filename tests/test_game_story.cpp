// M4.18c: the narrator in the game. Game tells it what happens (the menu, a run's start, a
// milestone every 250 m, the speed stepping up, a row of coins, the pause, the end of a run
// with or without a record) and speech() is the line to show; GameView draws it as Mint's
// corner, at one size on a screen and in a run. The lines follow the run's seed, and a pause
// changes none of them. On the shipped assets, story.txt among them.

#include "engine/render/renderer.hpp"
#include "game/game.hpp"
#include "game/play/input.hpp"
#include "game/story/narrator.hpp"
#include "game/story/story.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/view/portraits.hpp"
#include "game/view/screens.hpp"
#include "support/assets.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"
#include "support/ui_capture.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

using engine::Renderer;
using game::Game;
using game::GameState;
using game::GameView;
using game::Input;
using game::Narrator;
using game::StoryEvent;
using game::StoryLine;
using harness::advance;
using harness::kConfirm;
using harness::kDt;
using harness::kEscape;
using harness::makeGame;
using harness::makeMenuGame;
using harness::makeView;
using harness::speechQuads;
using uicapture::Quad;

namespace {

// What Mint says in `game` now, or "" for silence.
std::string said(const Game& game) {
    const StoryLine* line = game.speech();
    return line == nullptr ? std::string() : line->text;
}

// True when she says something and it belongs to `event`.
bool says(const Game& game, StoryEvent event) {
    const StoryLine* line = game.speech();
    return line != nullptr && line->event == event;
}

// A run with its first seconds already behind it, collisions off: it goes on until stopped.
Game ghostRun(std::uint32_t seed) {
    Game game = makeGame(seed);
    game.setGhost(true);
    return game;
}

std::array<float, 4> asArray(math::Vec4 v) {
    return {v.x, v.y, v.z, v.w};
}

// `near` is a macro in the Windows headers.
bool about(float a, float b, float tolerance = 1e-3F) {
    return a - b < tolerance && b - a < tolerance;
}

} // namespace

TEST_CASE("Game: the menu has a line, and the run's start takes its place",
          "[game][story][assets]") {
    Game game = makeMenuGame(7);
    REQUIRE(says(game, StoryEvent::Menu));
    const std::string menu = said(game);

    SECTION("a screen's line has no clock: it is there as long as the menu is") {
        advance(game, 600);
        CHECK(said(game) == menu);
    }
    SECTION("Space starts the run, and the run opens with a start line") {
        game.update(kDt, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        CHECK(says(game, StoryEvent::Start));
    }
    SECTION("the menu's line follows the seed the menu was made with") {
        CHECK(said(makeMenuGame(7)) == menu);
        std::set<std::string> lines;
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            lines.insert(said(makeMenuGame(seed)));
        }
        CHECK(lines.size() > 1); // not one line for every seed
    }
}

TEST_CASE("Game: a run's line stays Narrator::kHold seconds of run time", "[game][story][assets]") {
    Game game = makeGame(7);
    REQUIRE(says(game, StoryEvent::Start));
    const std::string start = said(game);
    const int hold = static_cast<int>(Narrator::kHold / kDt); // frames

    advance(game, hold - 5);
    CHECK(said(game) == start);
    advance(game, 10);
    CHECK(game.speech() == nullptr);
    REQUIRE(game.state() == GameState::Running); // the opening metres have no obstacle
}

TEST_CASE("Game: Mint speaks at every milestone, across an origin rebase",
          "[game][story][assets]") {
    STATIC_CHECK(Game::kMilestone == 250.0F);
    // The second mark, 500 m, lies past the first rebase of the origin.
    STATIC_CHECK(Game::kRebaseDistance < 2.0F * Game::kMilestone);
    Game game = ghostRun(7);

    int marks = 0;
    std::string last;
    for (int frame = 0; frame < 60 * 180 && marks < 3; ++frame) {
        const int before = static_cast<int>(game.distance() / Game::kMilestone);
        game.update(kDt, Input{});
        if (static_cast<int>(game.distance() / Game::kMilestone) > before) {
            ++marks;
            INFO("mark " << marks << " at " << game.distance() << " m");
            // In the very step that passes the mark, whatever was up before it.
            REQUIRE(says(game, StoryEvent::Milestone));
            CHECK(said(game) != last); // never the line of the mark before
            last = said(game);
        }
    }
    CHECK(marks == 3);
    CHECK(game.distance() > 3.0F * Game::kMilestone);
}

TEST_CASE("Game: the speed stepping up and a row of coins speak at their own moments",
          "[game][story][assets]") {
    STATIC_CHECK(Game::kSpeedSteps == 3);
    STATIC_CHECK(Game::kCoinRow == 3);
    const game::GameTuning tuning = assets::shippedTuning();

    // Passive ghost runs over several seeds, to the end of the speed ramp. Every time a new
    // line comes up, what the step before it did is checked against the line's event.
    int faster = 0;
    int coins = 0;
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        Game game = ghostRun(seed);
        const StoryLine* shown = game.speech();
        while (game.distance() < tuning.difficulty.rampDistance + 20.0F) {
            const float progressBefore = tuning.difficulty.progressAt(game.distance());
            const int scoreBefore = game.score();
            game.update(kDt, Input{});
            const StoryLine* now = game.speech();
            if (now == shown || now == nullptr) {
                shown = now;
                continue;
            }
            shown = now;
            INFO("seed " << seed << " at " << game.distance() << " m: " << now->text);
            if (now->event == StoryEvent::Faster) {
                ++faster;
                // The ramp passed a third in this step.
                const float progress = tuning.difficulty.progressAt(game.distance());
                CHECK(static_cast<int>(progress * 3.0F) > static_cast<int>(progressBefore * 3.0F));
            } else if (now->event == StoryEvent::Coins) {
                ++coins;
                CHECK(game.score() > scoreBefore); // a pickup in this step: the row's last
                CHECK(game.score() >= Game::kCoinRow);
            } else {
                // Nothing else can speak in a run that does not end.
                CHECK((now->event == StoryEvent::Start || now->event == StoryEvent::Milestone));
            }
        }
    }
    CHECK(faster > 0);
    CHECK(coins > 0);
}

TEST_CASE("Game: the end of a run has its line, a record another than a crash",
          "[game][story][assets]") {
    Game game = makeGame(7);
    advance(game, 30);

    SECTION("a first run beats no best, so it sets one: a line of the record") {
        game.endRun();
        REQUIRE(game.newBest());
        CHECK(says(game, StoryEvent::Best));
    }
    SECTION("a run under the best: a line of the crash") {
        game.setBestDistance(5000);
        game.endRun();
        REQUIRE_FALSE(game.newBest());
        CHECK(says(game, StoryEvent::Crash));
    }
    SECTION("the line stays while the game over screen does") {
        game.endRun();
        const std::string over = said(game);
        advance(game, 600);
        CHECK(said(game) == over);
    }
    SECTION("a real crash speaks too, in the step that ends the run") {
        game.setBestDistance(5000);
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 120) {
            game.update(kDt, Input{});
            ++frames;
        }
        REQUIRE(game.state() == GameState::GameOver); // a passive run dies within two minutes
        CHECK(says(game, StoryEvent::Crash));
    }
    SECTION("the retry opens the next run with a start line of the next seed") {
        game.endRun();
        const std::uint32_t seed = game.seed();
        game.update(kDt, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        CHECK(game.seed() == seed + 1);
        CHECK(says(game, StoryEvent::Start));
        // What a run made with that seed opens with.
        CHECK(said(game) == said(makeGame(seed + 1)));
    }
}

TEST_CASE("Game: the pause has its line, and the run's line comes back after it",
          "[game][story][assets]") {
    Game game = makeGame(7);
    const std::string start = said(game);
    advance(game, 30); // half a second into the start line's three

    game.update(kDt, kEscape);
    REQUIRE(game.state() == GameState::Paused);
    CHECK(says(game, StoryEvent::Pause));

    SECTION("it stays as long as the pause, with no clock running under it") {
        const std::string pause = said(game);
        advance(game, 900); // fifteen seconds paused
        CHECK(said(game) == pause);
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Running);
        CHECK(said(game) == start); // and the start line still has its time left
    }
    SECTION("the run's line ends at the same moment of the run as without the pause") {
        game.update(kDt, kEscape);
        Game twin = makeGame(7);
        advance(twin, 30);
        // Step both until the paused one falls silent: the twin does in the same step.
        int steps = 0;
        while (game.speech() != nullptr && steps < 600) {
            REQUIRE(twin.speech() != nullptr);
            game.update(kDt, Input{});
            twin.update(kDt, Input{});
            ++steps;
        }
        CHECK(steps > 100);
        CHECK(twin.speech() == nullptr);
    }
    SECTION("pausing twice says two different things") {
        const std::string first = said(game);
        game.update(kDt, kEscape);
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        CHECK(says(game, StoryEvent::Pause));
        CHECK(said(game) != first);
    }
}

TEST_CASE("Game: a seed replays its lines, and a pause changes none of them",
          "[game][story][assets]") {
    // What Mint says after each step of a ghost run, 45 seconds of it. With `pauseAfter` the
    // run is paused after that many steps, left paused for a while, and resumed; only the
    // steps of the run itself are recorded.
    const auto lines = [](std::uint32_t seed, int pauseAfter) {
        Game game = ghostRun(seed);
        std::vector<std::string> out;
        const int steps = 60 * 45;
        out.reserve(static_cast<std::size_t>(steps));
        for (int step = 0; step < steps; ++step) {
            if (step == pauseAfter) {
                game.update(kDt, kEscape);
                advance(game, 100);
                game.update(kDt, kEscape);
            }
            game.update(kDt, Input{});
            out.push_back(said(game));
        }
        return out;
    };
    const std::vector<std::string> run = lines(7, -1);

    SECTION("the run says several things, with silence between") {
        const std::set<std::string> different(run.begin(), run.end());
        CHECK(different.contains(""));
        CHECK(different.size() >= 4); // silence, the start, a milestone, and more
    }
    SECTION("the same seed says the same thing in every step") {
        CHECK(lines(7, -1) == run);
    }
    SECTION("another seed is another run") {
        CHECK(lines(8, -1) != run);
    }
    SECTION("a pause in the first line, in a silence or late in the run changes nothing") {
        for (const int pauseAfter : {40, 60 * 5, 60 * 20, 60 * 33}) {
            INFO("paused after step " << pauseAfter);
            CHECK(lines(7, pauseAfter) == run);
        }
    }
}

TEST_CASE("GameView draws Mint's corner: one size on a screen and in a run, the screen's accent",
          "[game][story][assets]") {
    namespace screens = game::screens;
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    Game game = makeMenuGame(7);
    const GameView view = makeView(game);

    // One frame of the game; its interface quads in submit order. Mesh draws are recorded too,
    // with a source no quad has, so they are dropped here.
    const auto interface = [&] {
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
    };
    // The frame's picture quads: her face, when she speaks.
    const auto faces = [&] {
        std::vector<Quad> out;
        for (const Quad& quad : interface()) {
            if (quad.picture()) {
                out.push_back(quad);
            }
        }
        return out;
    };
    const float top = Renderer::kCanvasHeight;

    SECTION("the menu: her face at full size, in teal, with the line's own face") {
        const std::vector<Quad> drawn = faces();
        REQUIRE(drawn.size() == 1);
        REQUIRE(game.speech() != nullptr);
        CHECK(drawn[0].cell == asArray(game::faceCell(game.speech()->face)));
        CHECK(about(drawn[0].rect[2], screens::kFaceSize));
        CHECK(about(drawn[0].left(), screens::kFaceLeft));
        CHECK(about(top - drawn[0].top(), screens::kFaceTop));
        CHECK(drawn[0].border == asArray(screens::kTeal));
    }
    SECTION("the corner is drawn last, over the screen: the face, three shapes, the text") {
        const std::vector<Quad> quads = interface();
        const auto count = static_cast<std::size_t>(speechQuads(game));
        REQUIRE(quads.size() > count);
        const std::size_t first = quads.size() - count;
        CHECK(quads[first].picture());
        CHECK(quads[first + 1].shape());
        CHECK(quads[first + 2].shape());
        CHECK(quads[first + 3].shape());
        for (std::size_t i = first + 4; i < quads.size(); ++i) {
            CHECK(quads[i].glyph());
        }
    }
    SECTION("in a run: the same size and place as on a screen, in teal") {
        // The user's choice (2026-11-18): a message reads the same wherever it shows.
        game.update(kDt, kConfirm);
        REQUIRE(game.state() == GameState::Running);
        const std::vector<Quad> drawn = faces();
        REQUIRE(drawn.size() == 1);
        CHECK(about(drawn[0].rect[2], screens::kFaceSize));
        CHECK(about(drawn[0].left(), screens::kFaceLeft));
        CHECK(about(top - drawn[0].top(), screens::kFaceTop));
        CHECK(drawn[0].border == asArray(screens::kTeal));
        CHECK(drawn[0].cell == asArray(game::faceCell(game.speech()->face)));
    }
    SECTION("once the run's line is over the corner is empty") {
        game.update(kDt, kConfirm);
        advance(game, static_cast<int>(Narrator::kHold / kDt) + 10);
        REQUIRE(game.speech() == nullptr);
        CHECK(faces().empty());
    }
    SECTION("game over: full size again, in coral") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.endRun();
        const std::vector<Quad> drawn = faces();
        REQUIRE(drawn.size() == 1);
        CHECK(about(drawn[0].rect[2], screens::kFaceSize));
        CHECK(drawn[0].border == asArray(screens::kCoral));
    }
    SECTION("the pause: full size, in teal") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        const std::vector<Quad> drawn = faces();
        REQUIRE(drawn.size() == 1);
        CHECK(about(drawn[0].rect[2], screens::kFaceSize));
        CHECK(drawn[0].border == asArray(screens::kTeal));
    }
    SECTION("the orbit walk hides the corner, as it hides the screen") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        REQUIRE(game.speech() != nullptr);
        CHECK(faces().empty());
    }
}
