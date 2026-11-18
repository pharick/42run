// M4.23: the coins in a real run. Two scripted players on the shipped assets, at the base speed
// and at the top speed. One jumps every hurdle of a track of hurdles: each jump takes the whole
// arc of coins over its hurdle, and the top coin makes Mint speak. The other follows the lines
// on an empty track and presses a lane key where a line begins to change lane: it takes every
// coin of the diagonal. So the coins are laid along the path the player really takes.

#include "engine/math/vec.hpp"
#include "game/game.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/play/player.hpp"
#include "game/story/story.hpp"
#include "game/tuning.hpp"
#include "game/world/lanes.hpp"
#include "support/game_assets.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <vector>

using game::Collectible;
using game::CollectibleField;
using game::Game;
using game::GameState;
using game::Input;
using game::Obstacle;
using harness::makeGame;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step

// The shipped tuning at one constant speed, with one single-row pattern as dense as its gap
// allows; an empty row leaves the track without obstacles.
game::GameTuning trackOf(std::string_view row, float speed) {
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

// A coin the script expects to take: where it lies, and the pool entry it lies in.
struct Wanted {
    const Collectible* entry;
    math::Vec3 at;
};

// True when the coin is gone: its pool entry is dead, or holds another coin by now.
bool taken(const Wanted& coin) {
    return !coin.entry->live || !(coin.entry->position == coin.at);
}

// The lane a coin lies in, or nullopt between two lanes.
std::optional<int> laneOf(const Collectible& coin) {
    for (int lane = game::kMinLane; lane <= game::kMaxLane; ++lane) {
        if (std::fabs(coin.position.x - game::laneX(lane)) < 0.02F) {
            return lane;
        }
    }
    return std::nullopt;
}

// How many of `coins` the player did not take.
int missedOf(const std::vector<Wanted>& coins) {
    int missed = 0;
    for (const Wanted& coin : coins) {
        missed += taken(coin) ? 0 : 1;
    }
    return missed;
}

// The player's path at `speed`, as the game hands it to the coins.
game::RunShape shapeOf(const Game& game, float speed) {
    const game::PlayerTuning& tuning = game.player().tuning();
    return {.speed = speed,
            .jumpHeight = tuning.jumpHeight,
            .jumpDuration = tuning.jumpDuration,
            .laneEase = tuning.laneEase};
}

/* The jumping script */

// The nearest hurdle ahead in the middle lane, or null.
const Obstacle* hurdleAhead(const Game& game) {
    const Obstacle* hurdle = nullptr;
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live && o.lane == 0 && o.position.z < game.player().z() &&
            (hurdle == nullptr || o.position.z > hurdle->position.z)) {
            hurdle = &o;
        }
    }
    return hurdle;
}

// True when the floor is level from the takeoff to the landing of a jump over `hurdle`: there
// the jump is the one the coins assume.
bool flatAround(const Game& game, const Obstacle& hurdle, float length) {
    const float floor = game.track().floorAt(hurdle.position.z);
    return game.track().floorAt(hurdle.position.z + (0.5F * length) + 0.5F) == floor &&
           game.track().floorAt(hurdle.position.z - (0.5F * length) - 0.5F) == floor;
}

// The arc over `hurdle`: every coin of its lane that a jump of `length` over it lifts.
std::vector<Wanted> arcOver(const Game& game, const Obstacle& hurdle, float length) {
    std::vector<Wanted> arc;
    for (const Collectible& c : game.collectibles().items()) {
        const float along = c.position.z - hurdle.position.z;
        if (c.live && laneOf(c) == 0 && std::fabs(along) < 0.5F * length &&
            c.position.y > CollectibleField::kHeight + 0.01F) {
            arc.push_back({.entry = &c, .at = c.position});
        }
    }
    return arc;
}

// What a run of the jumping script came to.
struct ArcRun {
    int arcs{0};        // arcs flown over flat ground, with coins in them
    int coins{0};       // coins in those arcs
    int missed{0};      // of them, not taken
    int score{0};       // the game's score at the end
    bool spoke{false};  // Mint remarked on the coins
    bool running{true}; // the run was still going at the end
    float distance{0.0F};
};

// A minute on a track of hurdles in the middle lane: a jump for each, half a jump's length
// before it, so that its top is over the hurdle. Ghost mode: a hurdle right after a rising ramp
// cannot be cleared from the ramp, and that is the track's matter, not the coins'.
ArcRun flyArcs(float speed) {
    Game game = makeGame(11, trackOf(".J.", speed));
    game.setGhost(true);
    const float length = speed * game.player().tuning().jumpDuration;

    ArcRun run;
    std::vector<Wanted> wanted;
    float landAt = 0.0F; // z past which the arc in `wanted` is behind the player
    for (int step = 0; step < 120 * 60 && game.state() == GameState::Running; ++step) {
        const Obstacle* hurdle = hurdleAhead(game);
        const bool jump = hurdle != nullptr &&
                          game.player().state() == game::PlayerState::Grounded &&
                          game.player().z() - hurdle->position.z <= 0.5F * length;
        if (jump && wanted.empty() && flatAround(game, *hurdle, length)) {
            wanted = arcOver(game, *hurdle, length);
            landAt = hurdle->position.z - (0.5F * length) - 0.5F;
        }
        game.update(kStep, Input{.play = {.jump = jump}});
        run.spoke = run.spoke ||
                    (game.speech() != nullptr && game.speech()->event == game::StoryEvent::Coins);
        if (!wanted.empty() && game.player().z() < landAt) {
            ++run.arcs;
            run.coins += static_cast<int>(wanted.size());
            run.missed += missedOf(wanted);
            wanted.clear();
        }
    }
    run.score = game.score();
    run.running = game.state() == GameState::Running;
    run.distance = game.distance();
    return run;
}

/* The line-following script */

// The nearest live coin ahead of the player, or null.
const Collectible* coinAhead(const Game& game) {
    const Collectible* next = nullptr;
    for (const Collectible& c : game.collectibles().items()) {
        if (c.live && c.position.z < game.player().z() - 0.05F &&
            (next == nullptr || c.position.z > next->position.z)) {
            next = &c;
        }
    }
    return next;
}

// The diagonal that begins with the coin `first`: the coins between the lanes, and the first
// ones in the new lane.
std::vector<Wanted> diagonalFrom(const Game& game, const Collectible& first, float last) {
    std::vector<Wanted> coins;
    for (const Collectible& c : game.collectibles().items()) {
        if (c.live && c.position.z <= first.position.z + 0.01F && c.position.z > last) {
            coins.push_back({.entry = &c, .at = c.position});
        }
    }
    return coins;
}

// The script's hands: which lane key to press this step, if any.
struct Follower {
    bool turning{false}; // a diagonal is being followed
    int sinceKey{1000};  // steps since the last lane key

    // A key toward `side` (below 0 is left), remembered so the next one waits a moment.
    [[nodiscard]] Input key(float side) {
        sinceKey = 0;
        Input input{};
        input.play.left = side < 0.0F;
        input.play.right = side > 0.0F;
        return input;
    }

    // A line in another lane, still a metre or more off: go there, a lane at a time.
    [[nodiscard]] Input approach(const Game& game, const Collectible& next, int lane) {
        turning = false;
        const int here = game.player().lane();
        if (lane == here || game.player().z() - next.position.z <= 1.0F || sinceKey <= 20) {
            return Input{};
        }
        return key(static_cast<float>(lane - here));
    }

    // The next coin lies between two lanes: the line turns here. The key goes down now, as the
    // player takes the last coin in the old lane. Sets `onTheLine` when the player is in the
    // lane the diagonal leaves: its first coin is then one metre of lane change to the side.
    [[nodiscard]] Input turn(const Game& game, const Collectible& next, const game::RunShape& run,
                             bool& onTheLine) {
        turning = true;
        const float side = next.position.x - game::laneX(game.player().lane());
        const float firstStep = game::kLaneWidth * (1.0F - CollectibleField::shiftLeft(1.0F, run));
        onTheLine = std::fabs(game.player().x() - game::laneX(game.player().lane())) < 0.1F &&
                    std::fabs(std::fabs(side) - firstStep) < 0.05F &&
                    game.player().z() - next.position.z < 1.6F;
        return key(side);
    }
};

// What a run of the line-following script came to.
struct TurnRun {
    int diagonals{0}; // lane changes followed from their first coin
    int coins{0};     // coins of those diagonals, and the first ones after them
    int missed{0};
    bool running{true};
    float distance{0.0F};
};

// A minute and a half on an empty track: the script goes to each line's lane, and where the
// line turns it presses the key toward the new lane.
TurnRun followLines(float speed) {
    Game game = makeGame(11, trackOf("", speed));
    const game::RunShape shape = shapeOf(game, speed);
    const float span = static_cast<float>(CollectibleField::shiftCells(shape)) +
                       static_cast<float>(CollectibleField::kAfterShift) - 0.5F;

    TurnRun run;
    Follower follower;
    std::vector<Wanted> wanted;
    float passedAt = 0.0F; // z past which the coins in `wanted` are behind the player
    for (int step = 0; step < 120 * 90 && game.state() == GameState::Running; ++step) {
        ++follower.sinceKey;
        Input input{};
        const Collectible* next = coinAhead(game);
        const std::optional<int> lane = next == nullptr ? std::nullopt : laneOf(*next);
        if (next != nullptr && lane) {
            input = follower.approach(game, *next, lane.value_or(0));
        } else if (next != nullptr && !follower.turning) {
            bool onTheLine = false;
            input = follower.turn(game, *next, shape, onTheLine);
            if (onTheLine && wanted.empty()) {
                wanted = diagonalFrom(game, *next, next->position.z - span);
                passedAt = next->position.z - span - 0.7F;
                ++run.diagonals;
            }
        }
        game.update(kStep, input);
        if (!wanted.empty() && game.player().z() < passedAt) {
            run.coins += static_cast<int>(wanted.size());
            run.missed += missedOf(wanted);
            wanted.clear();
        }
    }
    run.running = game.state() == GameState::Running;
    run.distance = game.distance();
    return run;
}

} // namespace

TEST_CASE("A jump timed for a hurdle takes the whole arc of coins over it",
          "[game][collectibles][assets]") {
    for (const float speed : {8.0F, 16.0F}) {
        const ArcRun run = flyArcs(speed);
        INFO("speed " << speed << ": " << run.arcs << " arcs, " << run.coins << " coins, "
                      << run.missed << " missed, after " << run.distance << " m");
        CHECK(run.running);
        CHECK(run.arcs >= 5);
        CHECK(run.coins >= 3 * run.arcs); // an arc is several coins, not its top alone
        CHECK(run.missed == 0);
        CHECK(run.score >= run.coins);
        CHECK(run.spoke); // the top coin of an arc is what Mint's coin lines are for
    }
}

TEST_CASE("A lane key pressed where a line turns takes every coin of the diagonal",
          "[game][collectibles][assets]") {
    for (const float speed : {8.0F, 16.0F}) {
        const TurnRun run = followLines(speed);
        INFO("speed " << speed << ": " << run.diagonals << " diagonals, " << run.coins << " coins, "
                      << run.missed << " missed, after " << run.distance << " m");
        CHECK(run.running);
        CHECK(run.diagonals >= 5);
        CHECK(run.coins >= 4 * run.diagonals);
        CHECK(run.missed == 0);
    }
}
