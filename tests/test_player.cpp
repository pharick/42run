// M2.2, M4.15e: game::Player, pure logic. Lane stepping and clamping, frame-rate independent
// easing, the jump derived from (height, duration), landing exactly on the ground, the collision
// box every hit test is given, and the fall of a player whose run has ended.

#include "engine/math/vec.hpp"
#include "game/play/input.hpp"
#include "game/play/player.hpp"
#include "game/world/aabb.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using game::Player;
using game::PlayerState;
using game::PlayerTuning;
using game::PlayInput;

namespace {

constexpr float k120Hz = 1.0F / 120.0F;
constexpr float k60Hz = 1.0F / 60.0F;

void advance(Player& player, int frames, float dt, const PlayInput& input = PlayInput{}) {
    for (int i = 0; i < frames; ++i) {
        player.update(dt, input);
    }
}

// Simulates a jump from the ground at `dt`; returns {apex height, frames in the air}.
struct JumpResult {
    float apex{0.0F};
    int airborneFrames{0};
};

JumpResult simulateJump(Player& player, float dt) {
    player.update(dt, PlayInput{.jump = true});
    JumpResult result{.apex = player.y(), .airborneFrames = 1};
    while (player.state() == PlayerState::Airborne) {
        player.update(dt, PlayInput{});
        result.apex = std::max(result.apex, player.y());
        ++result.airborneFrames;
        if (result.airborneFrames > 100000) {
            std::abort(); // never lands: a broken integrator must not hang the suite
        }
    }
    return result;
}

} // namespace

// ------------------------------------------------------------------ tuning
TEST_CASE("PlayerTuning derives gravity and take-off speed from height and duration",
          "[game][player]") {
    const PlayerTuning t{.jumpHeight = 1.0F, .jumpDuration = 0.6F};
    // Apex at T/2: h = g (T/2)^2 / 2  ->  g = 8h / T^2;  v0 = g T / 2 = 4h / T.
    CHECK_THAT(t.gravity(), Catch::Matchers::WithinRel(8.0F / 0.36F, 1e-5F));
    CHECK_THAT(t.takeoffSpeed(), Catch::Matchers::WithinRel(4.0F / 0.6F, 1e-5F));
    // Consistency: v0^2 / 2g is the apex and 2 v0 / g is the airtime.
    CHECK_THAT(t.takeoffSpeed() * t.takeoffSpeed() / (2.0F * t.gravity()),
               Catch::Matchers::WithinAbs(1.0, 1e-5));
    CHECK_THAT(2.0F * t.takeoffSpeed() / t.gravity(), Catch::Matchers::WithinAbs(0.6, 1e-5));

    const PlayerTuning tall{.jumpHeight = 2.0F, .jumpDuration = 1.0F};
    CHECK_THAT(tall.gravity(), Catch::Matchers::WithinRel(16.0F, 1e-5F));

    // The highest obstacle a jump clears sits jumpClearance under the apex (M3.6).
    CHECK_THAT(t.maxJumpTop(), Catch::Matchers::WithinAbs(1.0 - 0.2, 1e-6));
    const PlayerTuning stock{};
    CHECK_THAT(stock.maxJumpTop(),
               Catch::Matchers::WithinAbs(1.05, 1e-6)); // crate 1.0 yes, box stack 1.41 no
    CHECK(stock.maxJumpTop() < stock.jumpHeight);
    CHECK_THAT(tall.takeoffSpeed(), Catch::Matchers::WithinRel(8.0F, 1e-5F));
}

// ------------------------------------------------------------------ initial state
TEST_CASE("Player starts in the middle lane on the ground", "[game][player]") {
    const Player player;
    CHECK(player.lane() == 0);
    CHECK(player.x() == 0.0F);
    CHECK(player.y() == 0.0F);
    CHECK(player.verticalSpeed() == 0.0F);
    CHECK(player.state() == PlayerState::Grounded);
    CHECK(player.position() == math::Vec3(0.0F, 0.0F, 0.0F));
    CHECK(player.tuning().laneEase == 10.0F);
}

// ------------------------------------------------------------------ lanes
TEST_CASE("Lane input steps one lane per press and clamps at the edges", "[game][player]") {
    Player player;

    SECTION("right, right: the second press hits the edge") {
        player.update(k60Hz, PlayInput{.right = true});
        CHECK(player.lane() == 1);
        player.update(k60Hz, PlayInput{.right = true});
        CHECK(player.lane() == 1);
    }
    SECTION("left three times: clamped at -1, no wrap") {
        advance(player, 3, k60Hz, PlayInput{.left = true});
        CHECK(player.lane() == -1);
    }
    SECTION(
        "holding is not repeating: edges are the caller's job, so a held flag steps every frame") {
        // Documents the contract: main sends `pressed`, never `down`.
        advance(player, 5, k60Hz, PlayInput{.right = true});
        CHECK(player.lane() == 1); // clamped, but it did try to step each frame
    }
    SECTION("left and right in one frame move at most one lane") {
        player.update(k60Hz, PlayInput{.left = true, .right = true});
        CHECK(std::abs(player.lane()) <= 1);
    }
}

TEST_CASE("x eases to the lane center without overshoot", "[game][player]") {
    Player player;
    player.update(k60Hz, PlayInput{.right = true});
    float previous = player.x();
    CHECK(previous > 0.0F); // moving on the very first frame

    for (int i = 0; i < 120; ++i) {
        player.update(k60Hz, PlayInput{});
        CHECK(player.x() >= previous); // monotonic
        CHECK(player.x() <= 2.0F);     // never past the target
        previous = player.x();
    }
    CHECK_THAT(player.x(), Catch::Matchers::WithinAbs(2.0, 1e-3)); // settled after 2 s

    // Back to the middle from the right lane, same behaviour mirrored.
    player.update(k60Hz, PlayInput{.left = true});
    advance(player, 120, k60Hz);
    CHECK_THAT(player.x(), Catch::Matchers::WithinAbs(0.0, 1e-3));
}

TEST_CASE("Lane easing is frame-rate independent", "[game][player]") {
    // After 0.1 s with k = 10 the exact form leaves exp(-1) of the distance:
    // x = 2 * (1 - e^-1) = 1.2642. Any step size must give the same number.
    const auto xAfterTenthSecond = [](int frames, float dt) {
        Player player;
        player.update(0.0F, PlayInput{.right = true}); // zero-length frame: lane set, no motion
        advance(player, frames, dt);
        return player.x();
    };
    const float expected = 2.0F * (1.0F - std::exp(-1.0F));

    const float at120 = xAfterTenthSecond(12, k120Hz);
    const float at60 = xAfterTenthSecond(6, k60Hz);
    const float at20 = xAfterTenthSecond(2, 0.05F);
    const float oneStep = xAfterTenthSecond(1, 0.1F);

    CHECK_THAT(at120, Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
    CHECK_THAT(at60, Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
    CHECK_THAT(at20, Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
    CHECK_THAT(oneStep, Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
}

TEST_CASE("A zero dt changes nothing but the lane", "[game][player]") {
    Player player;
    player.update(0.0F, PlayInput{.right = true, .jump = true});
    CHECK(player.lane() == 1);
    CHECK(player.x() == 0.0F);
    CHECK(player.y() == 0.0F);
    CHECK(player.state() == PlayerState::Airborne); // the jump started, it just has not moved yet
}

// ------------------------------------------------------------------ jump
TEST_CASE("Space jumps 1.25 m in about 0.6 s and lands exactly on the ground", "[game][player]") {
    Player player;

    SECTION("at 120 Hz") {
        const JumpResult jump = simulateJump(player, k120Hz);
        // Semi-implicit Euler lands a little under the analytic apex (g*t*dt/2 ~ 4 cm here).
        CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(1.25, 0.06));
        CHECK_THAT(static_cast<float>(jump.airborneFrames) * k120Hz,
                   Catch::Matchers::WithinAbs(0.6, 2.0 / 120.0));
    }
    SECTION("at 60 Hz the numbers hold within a frame") {
        const JumpResult jump = simulateJump(player, k60Hz);
        CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(1.25, 0.1));
        CHECK_THAT(static_cast<float>(jump.airborneFrames) * k60Hz,
                   Catch::Matchers::WithinAbs(0.6, 2.0 / 60.0));
    }
    SECTION("landing is a clamp: y is exactly 0, speed exactly 0, state Grounded") {
        (void)simulateJump(player, k60Hz);
        CHECK(player.y() == 0.0F);
        CHECK(player.verticalSpeed() == 0.0F);
        CHECK(player.state() == PlayerState::Grounded);
        // ...and stays there without jitter.
        advance(player, 60, k60Hz);
        CHECK(player.y() == 0.0F);
        CHECK(player.state() == PlayerState::Grounded);
    }
    SECTION("y never goes below the ground during the flight") {
        player.update(k60Hz, PlayInput{.jump = true});
        int frames = 0;
        while (player.state() == PlayerState::Airborne) {
            CHECK(player.y() >= 0.0F);
            player.update(k60Hz, PlayInput{});
            REQUIRE(++frames < 1000); // never lands: a broken integrator must not hang the suite
        }
    }
}

TEST_CASE("No double jump, but lanes can change mid-air", "[game][player]") {
    Player player;
    player.update(k60Hz, PlayInput{.jump = true});
    advance(player, 10, k60Hz);
    REQUIRE(player.state() == PlayerState::Airborne);
    const float speedBefore = player.verticalSpeed();

    SECTION("a second press in the air is ignored") {
        player.update(k60Hz, PlayInput{.jump = true});
        CHECK(player.verticalSpeed() < speedBefore); // still decelerating, not relaunched
        CHECK(player.state() == PlayerState::Airborne);
    }
    SECTION("a lane press in the air is honoured") {
        player.update(k60Hz, PlayInput{.left = true});
        CHECK(player.lane() == -1);
        CHECK(player.state() == PlayerState::Airborne);
        int frames = 0;
        while (player.state() == PlayerState::Airborne) {
            player.update(k60Hz, PlayInput{});
            REQUIRE(++frames < 1000); // never lands: fail, do not hang
        }
        advance(player, 120, k60Hz);
        CHECK_THAT(player.x(), Catch::Matchers::WithinAbs(-2.0, 1e-3));
    }
}

TEST_CASE("Custom tuning: a 2 m, 1 s jump", "[game][player]") {
    Player player(PlayerTuning{.jumpHeight = 2.0F, .jumpDuration = 1.0F});
    const JumpResult jump = simulateJump(player, k120Hz);
    CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(2.0, 0.05));
    CHECK_THAT(static_cast<float>(jump.airborneFrames) * k120Hz,
               Catch::Matchers::WithinAbs(1.0, 2.0 / 120.0));
}

TEST_CASE("Player::setTuning: the next jump is the new one, a jump in flight is kept",
          "[game][player]") {
    SECTION("from the ground: the 2 m, 1 s jump as if constructed with it") {
        Player player;
        player.setTuning(PlayerTuning{.jumpHeight = 2.0F, .jumpDuration = 1.0F});
        CHECK(player.tuning().jumpHeight == 2.0F);
        CHECK(player.tuning().jumpDuration == 1.0F);
        const JumpResult jump = simulateJump(player, k120Hz);
        CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(2.0, 0.05));
        CHECK_THAT(static_cast<float>(jump.airborneFrames) * k120Hz,
                   Catch::Matchers::WithinAbs(1.0, 2.0 / 120.0));
    }
    SECTION("mid-air: y, lane and state survive, and the player still lands on the ground") {
        Player player;
        player.update(k120Hz, PlayInput{.right = true, .jump = true});
        advance(player, 20, k120Hz);
        REQUIRE(player.state() == PlayerState::Airborne);
        const float y = player.y();
        const float x = player.x();
        player.setTuning(PlayerTuning{.jumpHeight = 0.5F, .jumpDuration = 0.3F});
        CHECK(player.y() == y);
        CHECK(player.x() == x);
        CHECK(player.lane() == 1);
        CHECK(player.state() == PlayerState::Airborne);
        int frames = 0;
        while (player.state() == PlayerState::Airborne && frames < 1000) {
            player.update(k120Hz, PlayInput{});
            ++frames;
        }
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.y() == 0.0F);
        CHECK(frames < 120); // the heavier gravity brings it down well inside the old second
    }
}

// ------------------------------------------------------------------ forward motion
TEST_CASE("Player::moveForward runs toward -Z and update leaves z alone", "[game][player]") {
    Player player;
    player.moveForward(8.0F * k60Hz);
    CHECK_THAT(player.z(), Catch::Matchers::WithinAbs(-8.0 / 60.0, 1e-6));
    player.moveForward(1.0F);
    CHECK_THAT(player.z(), Catch::Matchers::WithinAbs(-1.0 - (8.0 / 60.0), 1e-6));
    CHECK(player.position().z == player.z());

    const float z = player.z();
    advance(player, 30, k60Hz, PlayInput{.right = true, .jump = true});
    CHECK(player.z() == z); // lanes and jumps never move the player along the track
    CHECK(player.position().x == player.x());
    CHECK(player.position().y == player.y());
}

// ------------------------------------------------------------------ reset
TEST_CASE("Player::reset returns to the starting state from mid-flight", "[game][player]") {
    Player player;
    player.update(k60Hz, PlayInput{.right = true, .jump = true});
    advance(player, 10, k60Hz);
    REQUIRE(player.state() == PlayerState::Airborne);
    REQUIRE(player.x() > 0.0F);

    player.moveForward(25.0F);
    player.reset();
    CHECK(player.lane() == 0);
    CHECK(player.x() == 0.0F);
    CHECK(player.y() == 0.0F);
    CHECK(player.z() == 0.0F);
    CHECK(player.verticalSpeed() == 0.0F);
    CHECK(player.state() == PlayerState::Grounded);
    // Tuning survives a reset.
    CHECK(player.tuning().jumpHeight == 1.25F);
}

// ------------------------------------------------------------------ M3.2: the floor moves
TEST_CASE("Player::setGround: a grounded player follows the floor up and down", "[game][player]") {
    Player player;
    player.setGround(0.5F);
    CHECK(player.y() == 0.5F);
    CHECK(player.state() == PlayerState::Grounded);
    CHECK(player.verticalSpeed() == 0.0F);

    player.setGround(-1.0F); // a step down is followed too: no fall, no bounce
    CHECK(player.y() == -1.0F);
    CHECK(player.state() == PlayerState::Grounded);

    advance(player, 10, k60Hz); // frames on the new floor stay put
    CHECK(player.y() == -1.0F);
    CHECK(player.state() == PlayerState::Grounded);
}

TEST_CASE("A jump from a raised floor lands on that floor, not at y = 0", "[game][player]") {
    Player raised;
    raised.setGround(1.0F);
    const JumpResult onFloor = simulateJump(raised, k120Hz);
    Player flat;
    const JumpResult onGround = simulateJump(flat, k120Hz);

    CHECK(onFloor.airborneFrames == onGround.airborneFrames);
    CHECK_THAT(onFloor.apex - 1.0F,
               Catch::Matchers::WithinAbs(static_cast<double>(onGround.apex), 1e-5));
    CHECK(raised.y() == 1.0F);
    CHECK(raised.state() == PlayerState::Grounded);

    SECTION("the same from below zero: the landing check uses the floor, not 0") {
        Player sunk;
        sunk.setGround(-1.0F);
        const JumpResult below = simulateJump(sunk, k120Hz);
        CHECK(below.airborneFrames == onGround.airborneFrames);
        CHECK(sunk.y() == -1.0F);
    }
}

TEST_CASE("Player::setGround mid-air: the floor drops away or rises to meet the feet",
          "[game][player]") {
    SECTION("a lower floor extends the fall and the player lands on it") {
        Player player;
        player.update(k120Hz, PlayInput{.jump = true});
        player.setGround(-1.0F); // stepped off a ledge at takeoff
        CHECK(player.state() == PlayerState::Airborne);
        int frames = 1;
        while (player.state() == PlayerState::Airborne && frames < 100000) {
            player.update(k120Hz, PlayInput{});
            ++frames;
        }
        CHECK(player.y() == -1.0F);
        CHECK(player.verticalSpeed() == 0.0F);
        Player flat;
        CHECK(frames > simulateJump(flat, k120Hz).airborneFrames);
    }
    SECTION("a floor below the feet changes nothing; one at or above them lands the player") {
        Player player;
        player.update(k120Hz, PlayInput{.jump = true});
        advance(player, 30, k120Hz); // 0.26 s in: near the apex
        const float y = player.y();
        REQUIRE(y > 0.9F);
        REQUIRE(player.state() == PlayerState::Airborne);

        player.setGround(y - 0.1F);
        CHECK(player.state() == PlayerState::Airborne);
        CHECK(player.y() == y);

        player.setGround(y + 0.2F); // the ramp came up under the feet
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.y() == y + 0.2F);
        CHECK(player.verticalSpeed() == 0.0F);

        player.update(k120Hz, PlayInput{}); // and stays on it
        CHECK(player.y() == y + 0.2F);
        CHECK(player.state() == PlayerState::Grounded);
    }
}

TEST_CASE("Player::reset puts the floor back at 0", "[game][player]") {
    Player player;
    player.setGround(3.0F);
    player.reset();
    CHECK(player.y() == 0.0F);
    const JumpResult jump = simulateJump(player, k120Hz);
    CHECK(player.y() == 0.0F); // landed at 0, not at 3
    CHECK(jump.apex > 1.1F);   // a full 1.25 m jump measured from the new floor...
    CHECK(jump.apex < 1.3F);   // ...not 3 m up
}

TEST_CASE(
    "Walking up the stairs profile: setGround after every sub-step keeps the feet on the slope",
    "[game][player]") {
    // The stairs chunk rises 1 m over the 2 m of chunk-local z in [-6, -4]. Game samples the floor
    // after each sub-step of at most 0.3 m; the player must sit exactly on the sampled floor.
    const auto floorAt = [](float z) { return std::clamp((-4.0F - z) / 2.0F, 0.0F, 1.0F); };
    Player player;
    bool onSlope = false;
    for (int i = 0; i < 40; ++i) {
        player.moveForward(0.3F);
        const float floor = floorAt(player.z());
        player.setGround(floor);
        CHECK(player.y() == floor);
        CHECK(player.state() == PlayerState::Grounded);
        onSlope = onSlope || (floor > 0.0F && floor < 1.0F);
    }
    CHECK(onSlope); // the ramp was sampled mid-way at least once
    CHECK(player.y() == 1.0F);
}

// ------------------------------------------------------------------ the collision box
// ------------------------------------------------------------------ fall (M4.15e)
TEST_CASE("Player::fall brings a player whose run has ended down, and does nothing else",
          "[game][player]") {
    Player player;

    SECTION("on the ground it changes nothing") {
        player.moveForward(3.0F);
        player.fall(k60Hz);
        CHECK(player.y() == 0.0F);
        CHECK(player.verticalSpeed() == 0.0F);
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.z() == -3.0F);
    }
    SECTION("coming down it is the jump's own arc: the same landing, on the same step") {
        Player twin;
        player.update(k120Hz, PlayInput{.jump = true});
        twin.update(k120Hz, PlayInput{.jump = true});
        int steps = 0;
        while (player.verticalSpeed() > 0.0F) {
            player.update(k120Hz, PlayInput{});
            twin.update(k120Hz, PlayInput{});
            REQUIRE(++steps < 1000); // never reaches the apex: fail, do not hang
        }
        steps = 0;
        while (twin.state() == PlayerState::Airborne) {
            player.fall(k120Hz);
            twin.update(k120Hz, PlayInput{});
            CHECK(player.y() == twin.y());
            CHECK(player.verticalSpeed() == twin.verticalSpeed());
            REQUIRE(++steps < 1000);
        }
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.y() == 0.0F);
        CHECK(player.verticalSpeed() == 0.0F);
        player.fall(k120Hz); // and it stays there
        CHECK(player.y() == 0.0F);
        CHECK(player.state() == PlayerState::Grounded);
    }
    SECTION("going up, the rise is cut short: the hit stopped the jump") {
        player.update(k120Hz, PlayInput{.jump = true});
        advance(player, 5, k120Hz);
        REQUIRE(player.verticalSpeed() > 4.0F);
        const float hitAt = player.y();
        player.fall(k120Hz);
        CHECK(player.y() < hitAt);
        CHECK(player.verticalSpeed() < 0.0F);
        CHECK_THAT(player.verticalSpeed(),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(-player.tuning().gravity() * k120Hz), 1e-4));
        float highest = player.y();
        int steps = 0;
        while (player.state() == PlayerState::Airborne) {
            player.fall(k120Hz);
            highest = std::max(highest, player.y());
            REQUIRE(++steps < 1000);
        }
        CHECK(highest < hitAt);
        CHECK(player.y() == 0.0F);
    }
    SECTION("x, z and the lane stay: a lane change under way is not carried on") {
        player.update(k120Hz, PlayInput{.right = true, .jump = true});
        advance(player, 10, k120Hz);
        player.moveForward(5.0F);
        const float x = player.x();
        REQUIRE(x > 0.1F);
        REQUIRE(x < 1.9F); // on its way to the lane at +2
        const int lane = player.lane();
        for (int i = 0; i < 200; ++i) {
            player.fall(k120Hz);
        }
        CHECK(player.x() == x);
        CHECK(player.z() == -5.0F);
        CHECK(player.lane() == lane);
        CHECK(player.state() == PlayerState::Grounded);
    }
    SECTION("it lands on the floor it was given, not at 0") {
        player.setGround(0.5F);
        player.update(k120Hz, PlayInput{.jump = true});
        advance(player, 20, k120Hz);
        for (int i = 0; i < 200; ++i) {
            player.fall(k120Hz);
        }
        CHECK(player.y() == 0.5F);
        CHECK(player.state() == PlayerState::Grounded);
    }
    SECTION("a zero step moves nothing") {
        player.update(k120Hz, PlayInput{.jump = true});
        advance(player, 40, k120Hz); // past the apex
        REQUIRE(player.verticalSpeed() < 0.0F);
        const float y = player.y();
        const float speed = player.verticalSpeed();
        player.fall(0.0F);
        CHECK(player.y() == y);
        CHECK(player.verticalSpeed() == speed);
    }
}

// M4.24: the kick up a player gets from coming down on an obstacle.
TEST_CASE("Player::bounce kicks the player up from where it is, and gravity takes over",
          "[game][player]") {
    const PlayerTuning tuning;
    const float kick = 0.5F * tuning.takeoffSpeed();

    SECTION("in the air on the way down: the fall turns into a rise from that height") {
        Player player;
        player.update(k120Hz, PlayInput{.jump = true});
        while (player.verticalSpeed() > -2.0F) {
            player.update(k120Hz, PlayInput{});
        }
        REQUIRE(player.state() == PlayerState::Airborne);
        const float from = player.y();
        player.bounce(kick);
        CHECK(player.state() == PlayerState::Airborne);
        CHECK(player.verticalSpeed() == kick);
        CHECK(player.y() == from); // the kick moves nothing by itself
        // It climbs kick^2 / 2g above where it was hit, then comes down and lands.
        float highest = from;
        int frames = 0;
        while (player.state() == PlayerState::Airborne && frames < 1000) {
            player.update(k120Hz, PlayInput{});
            highest = std::max(highest, player.y());
            ++frames;
        }
        CHECK(highest - from ==
              Catch::Approx(kick * kick / (2.0F * tuning.gravity())).margin(0.03));
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.y() == 0.0F);
    }
    SECTION("on the ground it lifts the player off, like a small jump") {
        Player player;
        player.bounce(kick);
        CHECK(player.state() == PlayerState::Airborne);
        player.update(k120Hz, PlayInput{});
        CHECK(player.y() > 0.0F);
        advance(player, 120, k120Hz);
        CHECK(player.state() == PlayerState::Grounded);
        CHECK(player.y() == 0.0F);
    }
    SECTION("it leaves the lane, x and z alone, and a jump key in the air still does nothing") {
        Player player;
        player.moveForward(12.0F);
        player.update(k120Hz, PlayInput{.right = true});
        const int lane = player.lane();
        const float x = player.x();
        player.bounce(kick);
        CHECK(player.lane() == lane);
        CHECK(player.x() == x);
        CHECK(player.z() == -12.0F);
        player.update(k120Hz, PlayInput{.jump = true});
        CHECK(player.verticalSpeed() < kick); // gravity only: no second takeoff
    }
}

TEST_CASE("Player::box is kSize around the player, shrunk by the skin", "[game][player]") {
    STATIC_CHECK(Player::kSkin > 0.0F);
    STATIC_CHECK(Player::kSkin < 0.1F);

    // kSize centered on (x, z), standing on y, kSkin shaved off every side.
    const auto expectBoxAt = [](const Player& player) {
        const game::Aabb box = player.box();
        const float halfWidth = (Player::kSize.x * 0.5F) - Player::kSkin;
        const float halfDepth = (Player::kSize.z * 0.5F) - Player::kSkin;
        const auto matches = [](float a, float b) { return std::fabs(a - b) <= 1e-4F; };
        CHECK(matches(box.min.x, player.x() - halfWidth));
        CHECK(matches(box.max.x, player.x() + halfWidth));
        CHECK(matches(box.min.y, player.y() + Player::kSkin));
        CHECK(matches(box.max.y, player.y() + Player::kSize.y - Player::kSkin));
        CHECK(matches(box.min.z, player.z() - halfDepth));
        CHECK(matches(box.max.z, player.z() + halfDepth));
    };

    Player player;
    SECTION("at the start: around the origin, never below the floor") {
        expectBoxAt(player);
        // Standing on the floor never overlaps the floor's top face (y = 0), skin or not.
        CHECK(player.box().min.y >= 0.0F);
    }
    SECTION("it follows the player: right lane, mid-jump, some way down the track") {
        player.update(k60Hz, PlayInput{.right = true, .jump = true});
        advance(player, 10, k60Hz);
        player.moveForward(37.5F);
        REQUIRE(player.x() > 0.0F);
        REQUIRE(player.y() > 0.0F);
        REQUIRE(player.z() == -37.5F);
        expectBoxAt(player);
    }
    SECTION("it follows the floor: a raised ground lifts the box with the feet") {
        player.setGround(2.0F);
        REQUIRE(player.y() == 2.0F);
        expectBoxAt(player);
    }
    SECTION("mid lane change the box is between the lanes: 0.42 m wide wherever x is") {
        player.update(k60Hz, PlayInput{.right = true});
        advance(player, 3, k60Hz);
        REQUIRE(player.x() > 0.0F);
        REQUIRE(player.x() < 2.0F);
        expectBoxAt(player);
        const game::Aabb box = player.box();
        CHECK(std::fabs((box.max.x - box.min.x) - (Player::kSize.x - (2.0F * Player::kSkin))) <=
              1e-4F);
    }
}
