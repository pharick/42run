// M2.2: game::Player, pure logic. Lane stepping and clamping, frame-rate independent easing,
// the jump derived from (height, duration), landing exactly on the ground.

#include "game/input.hpp"
#include "game/player.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using game::Input;
using game::Player;
using game::PlayerState;
using game::PlayerTuning;

namespace {

constexpr float k120Hz = 1.0F / 120.0F;
constexpr float k60Hz = 1.0F / 60.0F;

void advance(Player& player, int frames, float dt, const Input& input = Input{}) {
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
    player.update(dt, Input{.jump = true});
    JumpResult result{.apex = player.y(), .airborneFrames = 1};
    while (player.state() == PlayerState::Airborne) {
        player.update(dt, Input{});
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
    CHECK(player.tuning().laneWidth == 2.0F);
    STATIC_CHECK(Player::kMinLane == -1);
    STATIC_CHECK(Player::kMaxLane == 1);
}

// ------------------------------------------------------------------ lanes
TEST_CASE("Lane input steps one lane per press and clamps at the edges", "[game][player]") {
    Player player;

    SECTION("right, right: the second press hits the edge") {
        player.update(k60Hz, Input{.right = true});
        CHECK(player.lane() == 1);
        player.update(k60Hz, Input{.right = true});
        CHECK(player.lane() == 1);
    }
    SECTION("left three times: clamped at -1, no wrap") {
        advance(player, 3, k60Hz, Input{.left = true});
        CHECK(player.lane() == -1);
    }
    SECTION(
        "holding is not repeating: edges are the caller's job, so a held flag steps every frame") {
        // Documents the contract: main sends `pressed`, never `down`.
        advance(player, 5, k60Hz, Input{.right = true});
        CHECK(player.lane() == 1); // clamped, but it did try to step each frame
    }
    SECTION("left and right in one frame move at most one lane") {
        player.update(k60Hz, Input{.left = true, .right = true});
        CHECK(std::abs(player.lane()) <= 1);
    }
}

TEST_CASE("x eases to the lane centre without overshoot", "[game][player]") {
    Player player;
    player.update(k60Hz, Input{.right = true});
    float previous = player.x();
    CHECK(previous > 0.0F); // moving on the very first frame

    for (int i = 0; i < 120; ++i) {
        player.update(k60Hz, Input{});
        CHECK(player.x() >= previous); // monotonic
        CHECK(player.x() <= 2.0F);     // never past the target
        previous = player.x();
    }
    CHECK_THAT(player.x(), Catch::Matchers::WithinAbs(2.0, 1e-3)); // settled after 2 s

    // Back to the middle from the right lane, same behaviour mirrored.
    player.update(k60Hz, Input{.left = true});
    advance(player, 120, k60Hz);
    CHECK_THAT(player.x(), Catch::Matchers::WithinAbs(0.0, 1e-3));
}

TEST_CASE("Lane easing is frame-rate independent", "[game][player]") {
    // After 0.1 s with k = 10 the exact form leaves exp(-1) of the distance:
    // x = 2 * (1 - e^-1) = 1.2642. Any step size must give the same number.
    const auto xAfterTenthSecond = [](int frames, float dt) {
        Player player;
        player.update(0.0F, Input{.right = true}); // zero-length frame: lane set, no motion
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
    player.update(0.0F, Input{.right = true, .jump = true});
    CHECK(player.lane() == 1);
    CHECK(player.x() == 0.0F);
    CHECK(player.y() == 0.0F);
    CHECK(player.state() == PlayerState::Airborne); // the jump started, it just has not moved yet
}

// ------------------------------------------------------------------ jump
TEST_CASE("Space jumps 1 m in about 0.6 s and lands exactly on the ground", "[game][player]") {
    Player player;

    SECTION("at 120 Hz") {
        const JumpResult jump = simulateJump(player, k120Hz);
        // Semi-implicit Euler lands a little under the analytic apex (g*t*dt/2 ~ 3 cm here).
        CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(1.0, 0.05));
        CHECK_THAT(static_cast<float>(jump.airborneFrames) * k120Hz,
                   Catch::Matchers::WithinAbs(0.6, 2.0 / 120.0));
    }
    SECTION("at 60 Hz the numbers hold within a frame") {
        const JumpResult jump = simulateJump(player, k60Hz);
        CHECK_THAT(jump.apex, Catch::Matchers::WithinAbs(1.0, 0.08));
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
        player.update(k60Hz, Input{.jump = true});
        while (player.state() == PlayerState::Airborne) {
            CHECK(player.y() >= 0.0F);
            player.update(k60Hz, Input{});
        }
    }
}

TEST_CASE("No double jump, but lanes can change mid-air", "[game][player]") {
    Player player;
    player.update(k60Hz, Input{.jump = true});
    advance(player, 10, k60Hz);
    REQUIRE(player.state() == PlayerState::Airborne);
    const float speedBefore = player.verticalSpeed();

    SECTION("a second press in the air is ignored") {
        player.update(k60Hz, Input{.jump = true});
        CHECK(player.verticalSpeed() < speedBefore); // still decelerating, not relaunched
        CHECK(player.state() == PlayerState::Airborne);
    }
    SECTION("a lane press in the air is honoured") {
        player.update(k60Hz, Input{.left = true});
        CHECK(player.lane() == -1);
        CHECK(player.state() == PlayerState::Airborne);
        while (player.state() == PlayerState::Airborne) {
            player.update(k60Hz, Input{});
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

// ------------------------------------------------------------------ forward motion
TEST_CASE("Player::moveForward runs toward -Z and update leaves z alone", "[game][player]") {
    Player player;
    player.moveForward(8.0F * k60Hz);
    CHECK_THAT(player.z(), Catch::Matchers::WithinAbs(-8.0 / 60.0, 1e-6));
    player.moveForward(1.0F);
    CHECK_THAT(player.z(), Catch::Matchers::WithinAbs(-1.0 - (8.0 / 60.0), 1e-6));
    CHECK(player.position().z == player.z());

    const float z = player.z();
    advance(player, 30, k60Hz, Input{.right = true, .jump = true});
    CHECK(player.z() == z); // lanes and jumps never move the player along the track
    CHECK(player.position().x == player.x());
    CHECK(player.position().y == player.y());
}

// ------------------------------------------------------------------ reset
TEST_CASE("Player::reset returns to the starting state from mid-flight", "[game][player]") {
    Player player;
    player.update(k60Hz, Input{.right = true, .jump = true});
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
    CHECK(player.tuning().jumpHeight == 1.0F);
}
