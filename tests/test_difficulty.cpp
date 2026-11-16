// M2.9: game::DifficultyTuning, the speed and obstacle-density curve as a function of distance run.
// Pure constexpr arithmetic; the defaults are the shipped tuning.

#include "game/play/difficulty.hpp"

#include <catch2/catch_amalgamated.hpp>

using game::DifficultyTuning;

namespace {
constexpr DifficultyTuning kDefault{};
} // namespace

TEST_CASE("DifficultyTuning defaults: 8 to 16 m/s over 600 m, obstacle density 0.22 to 0.50",
          "[game][difficulty]") {
    STATIC_CHECK(kDefault.baseSpeed == 8.0F);
    STATIC_CHECK(kDefault.maxSpeed == 16.0F);
    STATIC_CHECK(kDefault.rampDistance == 600.0F);
    STATIC_CHECK(kDefault.obstacleDensityStart == 0.22F);
    STATIC_CHECK(kDefault.obstacleDensityEnd == 0.50F);
    STATIC_CHECK(kDefault.obstacleDensityEnd > kDefault.obstacleDensityStart);
    STATIC_CHECK(kDefault.maxSpeed > kDefault.baseSpeed);
    STATIC_CHECK(kDefault.rampDistance > 0.0F);
}

TEST_CASE("progressAt clamps distance / ramp to [0, 1]", "[game][difficulty]") {
    STATIC_CHECK(kDefault.progressAt(0.0F) == 0.0F);
    STATIC_CHECK(kDefault.progressAt(300.0F) == 0.5F);
    STATIC_CHECK(kDefault.progressAt(600.0F) == 1.0F);
    STATIC_CHECK(kDefault.progressAt(6000.0F) == 1.0F);
    STATIC_CHECK(kDefault.progressAt(-50.0F) == 0.0F); // before the start line, never negative
}

TEST_CASE("speedAt is linear up to the cap and never below base", "[game][difficulty]") {
    STATIC_CHECK(kDefault.speedAt(0.0F) == 8.0F);
    STATIC_CHECK(kDefault.speedAt(150.0F) == 10.0F);
    STATIC_CHECK(kDefault.speedAt(300.0F) == 12.0F);
    STATIC_CHECK(kDefault.speedAt(600.0F) == 16.0F);
    STATIC_CHECK(kDefault.speedAt(10000.0F) == 16.0F);
    STATIC_CHECK(kDefault.speedAt(-1.0F) == 8.0F);

    SECTION("monotonic in distance") {
        float previous = kDefault.speedAt(0.0F);
        for (int d = 1; d <= 1000; ++d) {
            const float s = kDefault.speedAt(static_cast<float>(d));
            CHECK(s >= previous);
            previous = s;
        }
    }
    SECTION(
        "the plan's shape: speed = min(base + distance * k, max) with k = (max - base) / ramp") {
        constexpr float k = (16.0F - 8.0F) / 600.0F;
        for (const float d : {10.0F, 100.0F, 250.0F, 599.0F}) {
            CHECK_THAT(kDefault.speedAt(d),
                       Catch::Matchers::WithinAbs(static_cast<double>(8.0F + (d * k)), 1e-4));
        }
    }
    SECTION("the ramp is reached in about 52 s: v = 8 + d/75 gives d(t) = 600 (e^(t/75) - 1)") {
        // Integrate v(d) numerically at 120 Hz. 300 m (12 m/s) comes at ~30 s, 600 m (16 m/s)
        // at ~52 s, so a first-time player's 30-60 s run spans 12 m/s to the cap.
        float d = 0.0F;
        int framesTo300 = 0;
        int framesTo600 = 0;
        for (int frame = 0; frame < 60 * 120; ++frame) {
            d += kDefault.speedAt(d) / 120.0F;
            if (d < 300.0F) {
                framesTo300 = frame + 1;
            }
            if (d < 600.0F) {
                framesTo600 = frame + 1;
            }
        }
        CHECK(framesTo300 / 120 == 30);
        CHECK(framesTo600 / 120 == 51);
        CHECK(d > 700.0F);
        CHECK(d < 760.0F);
        CHECK(kDefault.speedAt(d) == 16.0F);
    }
}

TEST_CASE("densityAt rises from start to end along the ramp and stays a probability",
          "[game][difficulty]") {
    // M3.6: the chance that a candidate cell starts an obstacle pattern (ObstacleField::fill).
    STATIC_CHECK(kDefault.densityAt(0.0F) == 0.22F);
    STATIC_CHECK(kDefault.densityAt(600.0F) == 0.50F);
    STATIC_CHECK(kDefault.densityAt(9000.0F) == 0.50F);
    STATIC_CHECK(kDefault.densityAt(-10.0F) == 0.22F);
    CHECK_THAT(kDefault.densityAt(300.0F), Catch::Matchers::WithinAbs(0.36, 1e-6));
    float previous = kDefault.densityAt(0.0F);
    for (int d = 1; d <= 1000; ++d) {
        const float e = kDefault.densityAt(static_cast<float>(d));
        CHECK(e >= previous);
        CHECK(e >= 0.0F);
        CHECK(e <= 1.0F);
        previous = e;
    }
}

TEST_CASE("Custom tuning goes through the same formulas", "[game][difficulty]") {
    constexpr DifficultyTuning gentle{.baseSpeed = 6.0F,
                                      .maxSpeed = 9.0F,
                                      .rampDistance = 1200.0F,
                                      .obstacleDensityStart = 0.2F,
                                      .obstacleDensityEnd = 0.8F};
    STATIC_CHECK(gentle.speedAt(600.0F) == 7.5F);
    STATIC_CHECK(gentle.speedAt(2400.0F) == 9.0F);
    STATIC_CHECK(gentle.densityAt(600.0F) == 0.5F);
    CHECK_THAT(gentle.densityAt(1200.0F),
               Catch::Matchers::WithinAbs(0.8, 1e-6)); // lerp endpoint, float rounding

    // A flat curve: base == max keeps the constant-speed game of M2.3-M2.8.
    constexpr DifficultyTuning flat{.baseSpeed = 8.0F, .maxSpeed = 8.0F, .rampDistance = 1.0F};
    STATIC_CHECK(flat.speedAt(0.0F) == 8.0F);
    STATIC_CHECK(flat.speedAt(5000.0F) == 8.0F);
}
