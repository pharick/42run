// M4.24: the stumble on its own. The rule that tells a hit from above from a crash, over
// hand-made boxes: how far the player's feet are under the obstacle's top, whether the player is
// in the air, what the obstacle is, and whether a stumble is still wearing off. Then the
// slow-down: a factor on the speed that eases down to kSpeed and back up to 1, with no step in
// it. Pure logic, no assets, no GL.

#include "engine/math/vec.hpp"
#include "game/play/player.hpp"
#include "game/play/stumble.hpp"
#include "game/world/aabb.hpp"
#include "game/world/lane_occupancy.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>

using game::Aabb;
using game::CellKind;
using game::HitKind;
using game::PlayerState;
using game::Stumble;

namespace {

constexpr float kStep = 1.0F / 120.0F; // seconds, the game's fixed step

// A hurdle a metre tall on the floor at the origin, a lane wide.
constexpr Aabb kHurdle{.min = math::Vec3(-0.9F, 0.0F, -0.3F), .max = math::Vec3(0.9F, 1.0F, 0.3F)};

// The player's box with its bottom `under` metres below the hurdle's top, shifted `aside` in x.
Aabb feetUnderTop(float under, float aside = 0.0F) {
    const float bottom = kHurdle.max.y - under;
    return {.min = math::Vec3(aside - 0.21F, bottom, -0.16F),
            .max = math::Vec3(aside + 0.21F, bottom + 1.62F, 0.16F)};
}

} // namespace

TEST_CASE("Stumble's constants describe a slow-down that ends", "[game][stumble]") {
    STATIC_CHECK(Stumble::kDepth > 0.0F);
    STATIC_CHECK(Stumble::kSpeed > 0.0F);
    STATIC_CHECK(Stumble::kSpeed < 1.0F);
    STATIC_CHECK(Stumble::kDrop > 0.0F);
    STATIC_CHECK(Stumble::kRecovery > Stumble::kDrop); // down fast, back slowly
    STATIC_CHECK(Stumble::kDuration == Stumble::kDrop + Stumble::kRecovery);
    // The kick up off the top is a part of a jump, not another one.
    STATIC_CHECK(Stumble::kBounce > 0.0F);
    STATIC_CHECK(Stumble::kBounce < 1.0F);
    // A grounded player in front of the lowest thing the kit has (half a metre) has all of it
    // over the feet: more than the rule lets through, whatever its state.
    STATIC_CHECK(Stumble::kDepth < 0.5F);
}

TEST_CASE("Stumble::classify: a hit from above is a stumble, anything else a crash",
          "[game][stumble]") {
    const Stumble stumble;

    SECTION("in the air with the feet just under the top: a stumble, on a hurdle and on a hop") {
        CHECK(stumble.classify(feetUnderTop(0.05F), PlayerState::Airborne, kHurdle,
                               CellKind::Hurdle) == HitKind::Stumble);
        CHECK(stumble.classify(feetUnderTop(0.05F), PlayerState::Airborne, kHurdle,
                               CellKind::Hop) == HitKind::Stumble);
    }
    SECTION("kDepth is the line: a little less still stumbles, a little more crashes") {
        CHECK(stumble.classify(feetUnderTop(Stumble::kDepth - 0.01F), PlayerState::Airborne,
                               kHurdle, CellKind::Hurdle) == HitKind::Stumble);
        CHECK(stumble.classify(feetUnderTop(Stumble::kDepth + 0.01F), PlayerState::Airborne,
                               kHurdle, CellKind::Hurdle) == HitKind::Crash);
    }
    SECTION("head-on in the air, the whole hurdle over the feet: a crash") {
        CHECK(stumble.classify(feetUnderTop(1.0F), PlayerState::Airborne, kHurdle,
                               CellKind::Hurdle) == HitKind::Crash);
        CHECK(stumble.classify(feetUnderTop(0.6F), PlayerState::Airborne, kHurdle,
                               CellKind::Hurdle) == HitKind::Crash);
    }
    SECTION("on the ground it is a crash, however near the top the feet are") {
        CHECK(stumble.classify(feetUnderTop(1.0F), PlayerState::Grounded, kHurdle,
                               CellKind::Hurdle) == HitKind::Crash);
        CHECK(stumble.classify(feetUnderTop(0.05F), PlayerState::Grounded, kHurdle,
                               CellKind::Hurdle) == HitKind::Crash);
    }
    SECTION("a Dodge is a crash by its name, even with the feet at its top") {
        CHECK(stumble.classify(feetUnderTop(0.05F), PlayerState::Airborne, kHurdle,
                               CellKind::Dodge) == HitKind::Crash);
        CHECK(stumble.classify(feetUnderTop(0.05F), PlayerState::Airborne, kHurdle,
                               CellKind::Free) == HitKind::Crash);
    }
    SECTION("sideways it does not look: a clip at the edge is judged by its height") {
        CHECK(stumble.classify(feetUnderTop(0.05F, 1.0F), PlayerState::Airborne, kHurdle,
                               CellKind::Hurdle) == HitKind::Stumble);
        CHECK(stumble.classify(feetUnderTop(0.9F, 1.0F), PlayerState::Airborne, kHurdle,
                               CellKind::Hurdle) == HitKind::Crash);
    }
}

TEST_CASE("Stumble::classify: a second hit from above while the first wears off is a crash",
          "[game][stumble]") {
    Stumble stumble;
    const Aabb above = feetUnderTop(0.05F);
    REQUIRE(stumble.classify(above, PlayerState::Airborne, kHurdle, CellKind::Hurdle) ==
            HitKind::Stumble);

    stumble.start();
    CHECK(stumble.classify(above, PlayerState::Airborne, kHurdle, CellKind::Hurdle) ==
          HitKind::Crash);
    stumble.update(0.5F * Stumble::kDuration);
    CHECK(stumble.classify(above, PlayerState::Airborne, kHurdle, CellKind::Hop) == HitKind::Crash);
    stumble.update(0.6F * Stumble::kDuration); // worn off
    CHECK(stumble.classify(above, PlayerState::Airborne, kHurdle, CellKind::Hurdle) ==
          HitKind::Stumble);
}

TEST_CASE("Stumble: the speed eases down to kSpeed and back up to 1", "[game][stumble]") {
    Stumble stumble;

    SECTION("without a stumble the factor is 1") {
        CHECK_FALSE(stumble.active());
        CHECK(stumble.speedFactor() == 1.0F);
        stumble.update(1.0F);
        CHECK_FALSE(stumble.active());
        CHECK(stumble.speedFactor() == 1.0F);
    }
    SECTION("at start() it is still 1: the drop is eased, not a step") {
        stumble.start();
        CHECK(stumble.active());
        CHECK(stumble.speedFactor() == 1.0F);
        stumble.update(kStep);
        CHECK(stumble.speedFactor() < 1.0F);
        CHECK(stumble.speedFactor() > 0.95F); // one step in, hardly slower
    }
    SECTION("kDrop later it is at kSpeed, its slowest") {
        stumble.start();
        stumble.update(Stumble::kDrop);
        CHECK(stumble.active());
        CHECK(stumble.speedFactor() == Catch::Approx(Stumble::kSpeed));
    }
    SECTION("half the drop and half the recovery are half way") {
        const float half = 0.5F * (1.0F + Stumble::kSpeed);
        stumble.start();
        stumble.update(0.5F * Stumble::kDrop);
        CHECK(stumble.speedFactor() == Catch::Approx(half));
        stumble.update((0.5F * Stumble::kDrop) + (0.5F * Stumble::kRecovery));
        CHECK(stumble.speedFactor() == Catch::Approx(half));
    }
    SECTION("after kDuration it is 1 again, exactly, and stays there") {
        stumble.start();
        stumble.update(Stumble::kDuration - 0.01F);
        CHECK(stumble.active());
        CHECK(stumble.speedFactor() < 1.0F);
        stumble.update(0.02F);
        CHECK_FALSE(stumble.active());
        CHECK(stumble.speedFactor() == 1.0F);
        stumble.update(10.0F);
        CHECK(stumble.speedFactor() == 1.0F);
    }
    SECTION("step by step: down, then only up, never a jump, and kDuration in all") {
        stumble.start();
        float before = stumble.speedFactor();
        float lowest = before;
        float largestStep = 0.0F;
        int steps = 0;
        int turns = 0; // times the factor went from falling to rising
        bool falling = true;
        while (stumble.active() && steps < 10'000) {
            stumble.update(kStep);
            ++steps;
            const float now = stumble.speedFactor();
            turns += (falling && now > before) ? 1 : 0;
            falling = now < before;
            largestStep = std::max(largestStep, std::fabs(now - before));
            lowest = std::min(lowest, now);
            before = now;
        }
        CHECK(turns == 1);
        CHECK_FALSE(falling);
        CHECK(lowest >= Stumble::kSpeed);
        CHECK(lowest == Catch::Approx(Stumble::kSpeed).margin(0.01));
        CHECK(largestStep < 0.06F); // the first version dropped by half in one step
        CHECK(static_cast<float>(steps) * kStep ==
              Catch::Approx(Stumble::kDuration).margin(2.0F * kStep));
    }
    SECTION("reset() ends it at once, and start() while active begins it again") {
        stumble.start();
        stumble.update(0.5F * Stumble::kDuration);
        REQUIRE(stumble.speedFactor() < 1.0F);
        stumble.start();
        CHECK(stumble.speedFactor() == 1.0F);
        stumble.update(Stumble::kDrop);
        CHECK(stumble.speedFactor() == Catch::Approx(Stumble::kSpeed));
        stumble.reset();
        CHECK_FALSE(stumble.active());
        CHECK(stumble.speedFactor() == 1.0F);
    }
}
