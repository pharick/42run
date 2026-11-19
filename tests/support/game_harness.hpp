// What the game tests share, test_game.cpp, test_game_view.cpp, test_game_states.cpp,
// test_game_time.cpp and the scripted runs (test_game_coins.cpp, test_game_stumble.cpp): a game
// on the menu or with its first run under way, the keys that move it between screens, the
// frames that advance it, a track of one obstacle pattern, and what one of its frames left in
// the shared fake GL (the kitten's draws, the run hud's quad count, the light of the hour). On
// top of support/fake_gl.hpp, for tests that link game and platform and are marked ASSETS.
//
// Usage: `fakegl::install();` first, then `Game game = harness::makeGame();`. Name each helper
// once at the top of the test, `using harness::makeGame;`, and call it bare. A helper that only
// one of the files needs stays in that file. Nothing here counts allocations:
// support/alloc_counter.hpp is included by the test file itself.
#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/game.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/rig/kitten.hpp"
#include "game/story/story.hpp"
#include "game/tuning.hpp"
#include "game/view/game_view.hpp"
#include "game/view/screens.hpp"
#include "game/world/daylight.hpp"
#include "game/world/sky.hpp"
#include "platform/fs/fs.hpp"
#include "support/fake_gl.hpp"
#include "support/game_assets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace harness {

inline constexpr float kDt = 1.0F / 60.0F; // seconds, one frame

/** The key that starts, resumes and retries. */
inline constexpr game::Input kConfirm{.menu = {.confirm = true}};
/** Escape as main maps it: the run's pause, and the pause's and the inspector's way back. */
inline constexpr game::Input kEscape{.menu = {.resume = true}, .play = {.pause = true}};

/**
 * A game as Game::create leaves it: on the menu, the first run loaded behind it. Needs a fake GL
 * installed. Aborts when it does not load: Game is move-only without a default constructor, so
 * there is no value_or, and an abort keeps the optional's access checked for clang-tidy.
 */
inline game::Game makeMenuGame(std::uint32_t seed = game::Game::kDefaultSeed) {
    std::optional<game::Game> game = game::Game::create(platform::fs::assetRoot(), seed);
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

/**
 * The run of `game` started from the menu, as the player's Space does: a zero-length step, so
 * nothing has moved yet. Aborts when the game is not running after it.
 */
inline game::Game started(game::Game game) {
    game.update(0.0F, kConfirm);
    if (game.state() != game::GameState::Running) {
        std::abort();
    }
    return game;
}

/**
 * Steps `game` with no input until its change of state has arrived and the screen's keys work
 * (M4.25). On the menu and on a pause nothing moves meanwhile; on game over the fall goes on,
 * since the screen waits for the runner to sit; a run runs on. Aborts if it never arrives.
 */
inline void arrive(game::Game& game) {
    for (int step = 0; step < 600 && !game.screenReady(); ++step) {
        game.update(kDt, game::Input{});
    }
    if (!game.screenReady()) {
        std::abort();
    }
}

/**
 * One step of `deltaTime` seconds with `input`, as a player presses a key who has seen the
 * screen come: on a screen it waits for the screen first, with arrive(). In a run it does not
 * wait: the run's keys always work, and waiting would move the run.
 */
inline void press(game::Game& game, const game::Input& input, float deltaTime = kDt) {
    if (game.state() != game::GameState::Running) {
        arrive(game);
    }
    game.update(deltaTime, input);
}

/** A game with its first run under way: what every test of the run itself starts from. */
inline game::Game makeGame() {
    return started(makeMenuGame());
}

/** The same with the run's seed chosen. */
inline game::Game makeGame(std::uint32_t seed) {
    return started(makeMenuGame(seed));
}

/** The same with `tuning` in place of the shipped assets/tuning.txt. */
inline game::Game makeGame(std::uint32_t seed, const game::GameTuning& tuning) {
    std::optional<game::Game> game = game::Game::create(platform::fs::assetRoot(), seed, tuning);
    if (!game) {
        std::abort();
    }
    return started(std::move(*game));
}

/**
 * The shipped tuning at one constant speed, with one single-row pattern as dense as its gap
 * allows: ".J." is a track of hurdles in the middle lane. An empty row leaves the track without
 * obstacles. Aborts on a row that does not parse.
 */
inline game::GameTuning trackOf(std::string_view row, float speed) {
    game::GameTuning tuning = assets::shippedTuning();
    tuning.difficulty.baseSpeed = speed;
    tuning.difficulty.maxSpeed = speed;
    tuning.spawn.patterns = game::PatternSet{};
    if (row.empty()) {
        tuning.difficulty.obstacleDensityStart = 0.0F;
        tuning.difficulty.obstacleDensityEnd = 0.0F;
        return tuning;
    }
    game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
    if (!game::parsePatternRow(row, single.rows[0])) {
        std::abort();
    }
    tuning.spawn.patterns.items[0] = single;
    tuning.spawn.patterns.count = 1;
    tuning.difficulty.obstacleDensityStart = 1.0F;
    tuning.difficulty.obstacleDensityEnd = 1.0F;
    return tuning;
}

/** The nearest live obstacle ahead of the player in the middle lane, or null. */
inline const game::Obstacle* obstacleAhead(const game::Game& game) {
    const game::Obstacle* next = nullptr;
    for (const game::Obstacle& o : game.obstacles().items()) {
        if (o.live && o.lane == 0 && o.position.z < game.player().z() &&
            (next == nullptr || o.position.z > next->position.z)) {
            next = &o;
        }
    }
    return next;
}

/**
 * True when the floor is level from the takeoff to the landing of a jump of `length` metres
 * centered on `obstacle`, and half a metre more at each end: there a jump is the plain parabola.
 */
inline bool flatAround(const game::Game& game, const game::Obstacle& obstacle, float length) {
    const float floor = game.track().floorAt(obstacle.position.z);
    return game.track().floorAt(obstacle.position.z + (0.5F * length) + 0.5F) == floor &&
           game.track().floorAt(obstacle.position.z - (0.5F * length) - 0.5F) == floor;
}

/**
 * The view that draws `game`: the meshes of its kit and the interface font. Any game made from
 * the shipped assets has the same kit, so one view draws them all. Needs a fake GL installed.
 * Aborts when it does not load.
 */
inline game::GameView makeView(const game::Game& game) {
    std::optional<game::GameView> view =
        game::GameView::create(platform::fs::assetRoot(), game.kit());
    if (!view) {
        std::abort();
    }
    return std::move(*view);
}

/**
 * The light GameView::render uses this frame: `light` with its outside level scaled by the sky's at
 * the game's time of day (M4.10b), in the same two steps so the floats are bit for bit equal.
 */
inline game::LightTuning lightAt(const game::Game& game, game::LightTuning light) {
    light.outside *= game::skyAt(game.timeOfDay()).outside;
    return light;
}

/** How many quads Font::draw queues for `text`: one per character but the spaces (M4.17c). */
inline int inked(std::string_view text) {
    return static_cast<int>(text.size() - static_cast<std::size_t>(std::ranges::count(text, ' ')));
}

/**
 * How many quads screens::drawRunHud queues (M4.17d): the plate, the coin mark's rim and ring and
 * the rule, then one per character of the distance, its "m", the mark's "42" and the coins.
 */
inline int runHudQuads(int meters, int coins) {
    std::array<char, game::screens::kMaxNumberText> buffer{};
    const int distance = inked(game::screens::groupedNumber(buffer, meters));
    const int count = inked(game::screens::groupedNumber(buffer, coins));
    return 4 + distance + inked(game::screens::kMeterUnit) + inked("42") + count;
}

/** What the run hud submits for `game` as it stands. */
inline int runHudQuads(const game::Game& game) {
    return runHudQuads(static_cast<int>(game.distance()), game.score());
}

/**
 * How many quads the view submits for what Mint says in `game` now (M4.18): her face, the three
 * shapes of the bubble, then one per character of her name and of the line. 0 while she is
 * silent.
 */
inline int speechQuads(const game::Game& game) {
    const game::StoryLine* line = game.speech();
    return line == nullptr ? 0 : 4 + inked(game::screens::kSpeaker) + inked(line->text);
}

/** Runs `game` for `frames` updates of kDt, each with the same `input`. */
inline void advance(game::Game& game, int frames, const game::Input& input = game::Input{}) {
    for (int i = 0; i < frames; ++i) {
        game.update(kDt, input);
    }
}

/** One recorded draw of the fake GL: its model matrix and the VAO it was drawn with. */
struct Draw {
    math::Mat4 matrix;
    GLuint vao{0};
};

/** The translation column of `m`: where a draw's pivot is in the world. */
inline math::Vec3 translationOf(const math::Mat4& m) {
    return math::Vec3(m.at(0, 3), m.at(1, 3), m.at(2, 3));
}

/**
 * The draw whose pivot is `at`, allowing `slackY` above it (the bob); null when there is none.
 * The pointer is into `draws`.
 */
inline const Draw* findPart(const std::vector<Draw>& draws, math::Vec3 at, float slackY = 0.0F) {
    for (const Draw& d : draws) {
        const math::Vec3 t = translationOf(d.matrix);
        if (std::fabs(t.x - at.x) < 1e-4F && std::fabs(t.z - at.z) < 1e-4F && t.y >= at.y - 1e-4F &&
            t.y <= at.y + slackY + 1e-4F) {
            return &d;
        }
    }
    return nullptr;
}

/**
 * The kitten's draws of the last frame: every pivot in a box around the point on the floor it is
 * posed at, a body length before and behind and narrower than the gap to the runner, whose
 * nearest part is a hand 0.3 m away.
 */
inline std::vector<Draw> kittenDraws(math::Vec3 kittenFeet) {
    std::vector<Draw> out;
    const fakegl::State& g = fakegl::g;
    for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
        const math::Vec3 t = translationOf(g.modelMatrices[i]);
        if (std::fabs(t.x - kittenFeet.x) < 0.2F && std::fabs(t.z - kittenFeet.z) < 0.5F &&
            t.y >= kittenFeet.y - 1e-3F && t.y <= kittenFeet.y + 0.6F) {
            out.push_back({.matrix = g.modelMatrices[i], .vao = g.drawVaos[i]});
        }
    }
    return out;
}

/**
 * The kitten's hips among `draws`, or null: the pivot over the point it is posed at, between the
 * lowest the gallop rides and the height of straight legs. The thighs' pivots are at that height
 * too, a hip's width to each side, so x is matched as well.
 */
inline const Draw* findKittenHips(const std::vector<Draw>& draws, math::Vec3 kittenFeet) {
    const float lowest =
        game::KittenRig::kRootHeight + game::KittenRig::kRideHeight - game::KittenRig::kBob;
    return findPart(draws, kittenFeet + math::Vec3(0.0F, lowest, 0.0F),
                    game::KittenRig::kRootHeight - lowest);
}

} // namespace harness
