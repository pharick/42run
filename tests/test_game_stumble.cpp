// M4.24: the stumble in a real run, on the shipped assets. A script runs as a ghost to an
// obstacle on level ground, turns the collisions on and meets it in one of four ways. Coming
// down on a hurdle from above is a stumble: the player bounces off its top, the hurdle is
// spent and falls over, the run eases down to kSpeed of its speed and back in kDuration
// seconds, and Mint remarks on it (M4.18d). Head-on, or jumping into its face, is a crash. A
// Dodge is always a crash. A ghost notices nothing. And a stumble slows only the run: what is
// laid ahead is the same with it and without.

#include "engine/math/vec.hpp"
#include "game/game.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/player.hpp"
#include "game/play/stumble.hpp"
#include "game/story/story.hpp"
#include "game/world/track.hpp"
#include "support/fake_gl.hpp"
#include "support/game_harness.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

using game::Collectible;
using game::Game;
using game::GameState;
using game::Input;
using game::Obstacle;
using game::Player;
using game::PlayerState;
using game::Stumble;
using harness::flatAround;
using harness::makeGame;
using harness::obstacleAhead;
using harness::trackOf;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step
constexpr float kQuiet = 7.5F;         // seconds: the start's line and its cooldown are over
constexpr std::uint32_t kSeed = 11;

// How the script meets its obstacle.
enum class Approach : std::uint8_t {
    HeadOn,     // no jump at all
    FromAbove,  // a jump taken early, so that it comes down through the obstacle's top
    Late,       // a jump taken right in front of it: rising into its face
    OverTheTop, // a jump with its top over the obstacle: clears a hurdle, not a Dodge
};

// What the script is told beside the approach.
struct Script {
    bool ghost{false};   // meet the obstacle with the collisions off
    float from{60.0F};   // m run before an obstacle may be picked
    bool noCoins{false}; // pick one with no coin of its lane around: no line about coins
};

// What a meeting came to. The game is handed back, to go on with.
struct Meeting {
    Game game;
    bool met{false};          // an obstacle that fits came, and the script went through with it
    bool stumbled{false};     // stumbling() was seen
    bool spent{false};        // the obstacle was spent when the script ended
    bool spokeNear{false};    // Mint's line right after the hit was a near miss
    float laidAt{1.0e9F};     // m/s, the least speed() at which a new slot was laid ahead
    float slowest{1.0e9F};    // m/s, the least speed() seen from the takeoff on
    float topAt{0.0F};        // world y of the obstacle's top
    float farFace{0.0F};      // world z of the obstacle's far face
    float riseAfter{-1.0e9F}; // m/s, the player's vertical speed right after the hit
    float highest{-1.0e9F};   // world y, the highest the feet got from the hit on
    float fallen{0.0F};       // how far the obstacle had tipped when the script ended
    float hitAt{0.0F};        // m run when the stumble began
    int sinceHit{0};          // steps taken since
};

float middleOf(const Obstacle& o) {
    return 0.5F * (o.box.min.z + o.box.max.z);
}

// A place along the run that an origin rebase does not move: metres from the start line.
float runMetres(const Game& game, float z) {
    return game.distance() + (game.player().z() - z);
}

// The far edge of the track, in metres from the start line.
float frontier(const Game& game) {
    float farthest = 0.0F;
    for (const game::PlacedChunk& slot : game.track().chunks()) {
        farthest = std::max(farthest, runMetres(game, slot.zStart));
    }
    return farthest;
}

// How far before the obstacle's middle the jump starts.
float takeoffFor(const Game& game, const Obstacle& o, Approach approach) {
    const game::PlayerTuning& tuning = game.player().tuning();
    const float length = game.speed() * tuning.jumpDuration;
    if (approach == Approach::FromAbove) {
        // The part of the jump at which the box's bottom is back down at the obstacle's top.
        const float top = o.box.max.y - o.position.y - Player::kSkin;
        const float under = std::max(0.0F, 1.0F - (top / tuning.jumpHeight));
        return 0.5F * (1.0F + std::sqrt(under)) * length;
    }
    if (approach == Approach::Late) {
        return (o.box.max.z - middleOf(o)) + (0.5F * Player::kSize.z) + 0.4F;
    }
    return 0.5F * length; // OverTheTop; HeadOn never jumps
}

// True when no live coin of the middle lane lies within `reach` metres of the obstacle.
bool noCoinNear(const Game& game, const Obstacle& o, float reach) {
    return std::ranges::none_of(game.collectibles().items(), [&](const Collectible& c) {
        return c.live && std::fabs(c.position.x) < 1.0F &&
               std::fabs(c.position.z - middleOf(o)) < reach;
    });
}

// True when the script may take `o`: late enough in the run, far enough ahead for the takeoff,
// on level ground from the takeoff to the landing, and with the ghost out of the obstacle it
// has just run through.
bool fits(const Game& game, const Obstacle& o, float takeoff, const Script& how) {
    const float length = game.speed() * game.player().tuning().jumpDuration;
    const float reach = std::max(takeoff, 0.5F * length) + 1.0F;
    return game.runTime() >= kQuiet && game.distance() >= how.from &&
           game.obstacles().hit(game.player().box()) == nullptr &&
           game.player().z() - middleOf(o) >= takeoff + 0.5F && flatAround(game, o, 2.0F * reach) &&
           (!how.noCoins || noCoinNear(game, o, reach));
}

// One step of the script once it has its obstacle; keeps the meeting's notes.
void stepNoting(Meeting& meeting, bool jump) {
    Game& game = meeting.game;
    const bool before = game.stumbling();
    const float edge = frontier(game);
    game.update(kStep, Input{.play = {.jump = jump}});
    meeting.slowest = std::min(meeting.slowest, game.speed());
    if (game.stumbling() && !before) {
        meeting.stumbled = true;
        meeting.hitAt = game.distance();
        meeting.riseAfter = game.player().verticalSpeed();
        meeting.spokeNear =
            game.speech() != nullptr && game.speech()->event == game::StoryEvent::Near;
    }
    meeting.sinceHit += meeting.stumbled ? 1 : 0;
    if (meeting.stumbled) {
        meeting.highest = std::max(meeting.highest, game.player().y());
    }
    if (frontier(game) > edge + 1.0F) {
        meeting.laidAt = std::min(meeting.laidAt, game.speed());
    }
}

// Runs `game` as a ghost until an obstacle of the middle lane fits, then meets it by `approach`
// and stops a metre and a half past it, or when the run ends.
Meeting meet(Game game, Approach approach, const Script& how = {}) {
    Meeting meeting{.game = std::move(game)};
    Game& run = meeting.game;
    run.setGhost(true);
    const Obstacle* target = nullptr;
    float takeoff = 0.0F;
    for (int step = 0; step < 120 * 45 && target == nullptr; ++step) {
        const Obstacle* next = obstacleAhead(run);
        if (next != nullptr && fits(run, *next, takeoffFor(run, *next, approach), how)) {
            target = next;
            takeoff = takeoffFor(run, *next, approach);
        } else {
            run.update(kStep, Input{});
        }
    }
    if (target == nullptr) {
        return meeting;
    }
    meeting.met = true;
    meeting.topAt = target->box.max.y;
    meeting.farFace = target->box.min.z;
    run.setGhost(how.ghost);
    bool jumped = false;
    for (int step = 0; step < 120 * 10 && run.state() == GameState::Running &&
                       run.player().z() > target->box.min.z - 1.5F;
         ++step) {
        const bool jump = approach != Approach::HeadOn && !jumped &&
                          run.player().z() - middleOf(*target) <= takeoff;
        jumped = jumped || jump;
        stepNoting(meeting, jump);
    }
    meeting.spent = target->spent;
    meeting.fallen = target->fallen;
    return meeting;
}

// A game on a track of `row` in every slot, at one speed.
Game on(std::string_view row, float speed) {
    return makeGame(kSeed, trackOf(row, speed));
}

// Everything laid between `from` and `to` metres from the start line, the obstacles and then
// the coins: metres along, x and y. In the order of the run.
std::vector<std::array<float, 3>> laidBetween(const Game& game, float from, float to) {
    std::vector<std::array<float, 3>> out;
    const auto take = [&](math::Vec3 at) {
        const float along = runMetres(game, at.z);
        if (along >= from && along <= to) {
            out.push_back({along, at.x, at.y});
        }
    };
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live) {
            take(o.position);
        }
    }
    const std::size_t obstacles = out.size();
    for (const Collectible& c : game.collectibles().items()) {
        if (c.live) {
            take(c.position);
        }
    }
    const auto split = out.begin() + static_cast<std::ptrdiff_t>(obstacles);
    std::ranges::sort(out.begin(), split);
    std::ranges::sort(split, out.end());
    return out;
}

// True when the two lists hold the same things in the same places, to a millimetre.
bool sameLayout(const std::vector<std::array<float, 3>>& a,
                const std::vector<std::array<float, 3>>& b) {
    return a.size() == b.size() && std::ranges::equal(a, b, [](const auto& p, const auto& q) {
               return std::fabs(p[0] - q[0]) < 1e-3F && std::fabs(p[1] - q[1]) < 1e-3F &&
                      std::fabs(p[2] - q[2]) < 1e-3F;
           });
}

// Steps `game` as a ghost until it has run `metres`.
void ghostTo(Game& game, float metres) {
    game.setGhost(true);
    for (int step = 0; step < 120 * 90 && game.distance() < metres; ++step) {
        game.update(kStep, Input{});
    }
}

// A stumble on a track of hurdles with a new slot laid ahead deep in the slow-down, at under
// seven tenths of the speed: slow enough to space the rows a cell closer and to shorten the
// arcs, were they laid for the run's speed. The first of the places tried that gives one;
// `found` says whether any did.
Meeting stumbleWhileLaying(bool& found) {
    for (int place = 0; place < 20; ++place) {
        const float from = 60.0F + (7.0F * static_cast<float>(place));
        Meeting meeting = meet(on(".J.", 8.0F), Approach::FromAbove, {.from = from});
        meeting.game.setGhost(true);
        for (int step = 0; step < 120 * 3 && meeting.game.stumbling(); ++step) {
            stepNoting(meeting, false);
        }
        if (meeting.met && meeting.stumbled && meeting.laidAt < 0.7F * 8.0F) {
            found = true;
            return meeting;
        }
    }
    found = false;
    return meet(on(".J.", 8.0F), Approach::HeadOn, {.ghost = true});
}

} // namespace

TEST_CASE("A jump that comes down on a hurdle stumbles: the run goes on, slower",
          "[game][stumble][assets]") {
    fakegl::install();
    const float speed = GENERATE(8.0F, 16.0F);
    CAPTURE(speed);
    Meeting meeting = meet(on(".J.", speed), Approach::FromAbove);
    REQUIRE(meeting.met);
    Game& game = meeting.game;

    SECTION("the run goes on, the hurdle is spent, and the speed falls to kSpeed of the curve's") {
        CHECK(game.state() == GameState::Running);
        CHECK(meeting.stumbled);
        CHECK(meeting.spent);
        CHECK(meeting.slowest >= Stumble::kSpeed * speed);
        CHECK(meeting.slowest <= (Stumble::kSpeed + 0.01F) * speed);
        CHECK(game.stumbling()); // a metre and a half past the hurdle it has not worn off
        CHECK(game.speed() < speed);
    }
    SECTION("the speed has no step in it, and is the curve's again kDuration after the hit") {
        REQUIRE(meeting.stumbled);
        game.setGhost(true); // what comes next is not this test's matter
        float before = game.speed();
        float largestStep = 0.0F;
        for (int step = 0; step < 120 * 5 && game.stumbling(); ++step) {
            stepNoting(meeting, false);
            largestStep = std::max(largestStep, std::fabs(game.speed() - before));
            before = game.speed();
        }
        CHECK(largestStep < 0.06F * speed);
        CHECK_FALSE(game.stumbling());
        CHECK(game.speed() == speed);
        CHECK(static_cast<float>(meeting.sinceHit) * kStep ==
              Catch::Approx(Stumble::kDuration).margin(3.0F * kStep));
    }
    SECTION("the player bounces off the top and lands on the floor past the hurdle") {
        REQUIRE(game.state() == GameState::Running);
        // Up, at kBounce of a jump's takeoff, less the step or two of gravity since.
        const game::PlayerTuning& tuning = game.player().tuning();
        const float kick = Stumble::kBounce * tuning.takeoffSpeed();
        CHECK(meeting.riseAfter > 0.0F);
        CHECK(meeting.riseAfter == Catch::Approx(kick).margin(2.0F * tuning.gravity() * kStep));
        game.setGhost(true);
        for (int step = 0; step < 240 && game.player().state() != PlayerState::Grounded; ++step) {
            stepNoting(meeting, false);
        }
        CHECK(meeting.highest > meeting.topAt); // it did not sink into the hurdle
        CHECK(game.player().state() == PlayerState::Grounded);
        CHECK(game.player().y() == Catch::Approx(game.track().floorAt(game.player().z())));
        CHECK(game.player().z() + (0.5F * Player::kSize.z) < meeting.farFace);
    }
    SECTION("the spent hurdle falls over and lies flat before it is left behind") {
        REQUIRE(meeting.spent);
        CHECK(meeting.fallen > 0.0F);
        game.setGhost(true);
        const auto flat = [&] {
            return std::ranges::count_if(game.obstacles().items(), [](const Obstacle& o) {
                return o.live && o.spent && o.fallen == 1.0F;
            });
        };
        for (int step = 0; step < 60 && flat() == 0; ++step) {
            stepNoting(meeting, false);
        }
        CHECK(flat() == 1);
        // Not sooner than kTipTime after the hit. The script may have run past that already.
        CHECK(static_cast<float>(meeting.sinceHit) * kStep >=
              game::ObstacleField::kTipTime - (2.0F * kStep));
    }
}

TEST_CASE("The same hurdle met head-on, or jumped into, ends the run", "[game][stumble][assets]") {
    fakegl::install();
    const float speed = GENERATE(8.0F, 16.0F);
    CAPTURE(speed);

    SECTION("head-on, on the ground") {
        const Meeting meeting = meet(on(".J.", speed), Approach::HeadOn);
        REQUIRE(meeting.met);
        CHECK(meeting.game.state() == GameState::GameOver);
        CHECK_FALSE(meeting.stumbled);
        CHECK_FALSE(meeting.spent);
        CHECK(meeting.slowest == speed);
    }
    SECTION("a jump taken right in front of it: in the air, but with the hurdle over the feet") {
        const Meeting meeting = meet(on(".J.", speed), Approach::Late);
        REQUIRE(meeting.met);
        CHECK(meeting.game.state() == GameState::GameOver);
        CHECK_FALSE(meeting.stumbled);
        CHECK_FALSE(meeting.spent);
    }
    SECTION("a jump with its top over the hurdle clears it: no hit of either kind") {
        const Meeting meeting = meet(on(".J.", speed), Approach::OverTheTop);
        REQUIRE(meeting.met);
        CHECK(meeting.game.state() == GameState::Running);
        CHECK_FALSE(meeting.stumbled);
        CHECK_FALSE(meeting.spent);
        CHECK(meeting.slowest == speed);
        // And no near miss is spoken of: a clean jump is not one.
        const game::StoryLine* line = meeting.game.speech();
        CHECK((line == nullptr || line->event != game::StoryEvent::Near));
    }
}

TEST_CASE("A hop is stumbled on like a hurdle", "[game][stumble][assets]") {
    fakegl::install();
    const Meeting above = meet(on(".j.", 8.0F), Approach::FromAbove);
    REQUIRE(above.met);
    CHECK(above.game.state() == GameState::Running);
    CHECK(above.stumbled);
    CHECK(above.spent);

    const Meeting headOn = meet(on(".j.", 8.0F), Approach::HeadOn);
    REQUIRE(headOn.met);
    CHECK(headOn.game.state() == GameState::GameOver);
    CHECK_FALSE(headOn.stumbled);
}

TEST_CASE("A Dodge always ends the run", "[game][stumble][assets]") {
    fakegl::install();
    const float speed = GENERATE(8.0F, 16.0F);
    CAPTURE(speed);
    const Approach approach = GENERATE(Approach::HeadOn, Approach::OverTheTop, Approach::Late);
    CAPTURE(static_cast<int>(approach));

    const Meeting meeting = meet(on(".D.", speed), approach);
    REQUIRE(meeting.met);
    CHECK(meeting.game.state() == GameState::GameOver);
    CHECK_FALSE(meeting.stumbled);
    CHECK_FALSE(meeting.spent);
    CHECK_FALSE(meeting.game.stumbling());
}

TEST_CASE("Ghost mode ignores the crash and the stumble", "[game][stumble][assets]") {
    fakegl::install();
    const Approach approach = GENERATE(Approach::HeadOn, Approach::FromAbove, Approach::Late);
    CAPTURE(static_cast<int>(approach));

    const Meeting meeting = meet(on(".J.", 8.0F), approach, {.ghost = true});
    REQUIRE(meeting.met);
    CHECK(meeting.game.state() == GameState::Running);
    CHECK_FALSE(meeting.stumbled);
    CHECK_FALSE(meeting.spent);
    CHECK(meeting.slowest == 8.0F);
    CHECK_FALSE(meeting.spokeNear);
    CHECK(meeting.fallen == 0.0F);
}

TEST_CASE("Mint remarks on a stumble: a near miss", "[game][stumble][story][assets]") {
    fakegl::install();
    // A hurdle with no coins around it, so that no line about coins is up when it comes.
    const Meeting meeting = meet(on(".J.", 8.0F), Approach::FromAbove, {.noCoins = true});
    REQUIRE(meeting.met);
    REQUIRE(meeting.stumbled);
    CHECK(meeting.spokeNear);
    REQUIRE(meeting.game.speech() != nullptr);
    CHECK(meeting.game.speech()->event == game::StoryEvent::Near);
}

TEST_CASE("A stumble slows the run, not what is laid ahead of it", "[game][stumble][assets]") {
    fakegl::install();
    // The obstacle rows are spaced, and the coin arcs shaped, for the curve's speed. A slot laid
    // while the run is slow must be the one a run that never stumbled gets.
    bool found = false;
    Meeting meeting = stumbleWhileLaying(found);
    REQUIRE(found);
    const float end = meeting.hitAt + 30.0F;
    ghostTo(meeting.game, end);

    Game plain = on(".J.", 8.0F);
    ghostTo(plain, end);

    // From a little ahead of both players to short of the track's far edge: all of it laid in
    // both, none of it retired, and the slots laid during the slow-down are in it.
    const auto slowed = laidBetween(meeting.game, end + 5.0F, end + 72.0F);
    const auto reference = laidBetween(plain, end + 5.0F, end + 72.0F);
    REQUIRE(reference.size() > 20);
    CHECK(slowed.size() == reference.size());
    CHECK(sameLayout(slowed, reference));
}
