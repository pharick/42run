// M4.2: engine::FixedStep turns frame deltas into whole simulation steps plus the fraction that
// render blends by. Pure arithmetic: the tests feed it deltas in place of FrameTimer::tick.

#include "engine/time/fixed_step.hpp"
#include "engine/time/frame_timer.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdlib>

using engine::FixedStep;

namespace {

// A step that binary floats hold exactly, so whole multiples leave nothing behind.
constexpr float kExactStep = 0.125F;

// Steps run by `frames` frames of `frameSeconds` each at the default 120 Hz.
int stepsOver(int frames, float frameSeconds) {
    FixedStep fixedStep;
    int steps = 0;
    for (int i = 0; i < frames; ++i) {
        steps += fixedStep.consume(frameSeconds);
    }
    return steps;
}

} // namespace

TEST_CASE("FixedStep starts empty at 120 Hz", "[engine][step]") {
    const FixedStep fixedStep;
    CHECK(fixedStep.stepSeconds() == FixedStep::kStepSeconds);
    CHECK(FixedStep::kStepSeconds == 1.0F / 120.0F);
    CHECK(fixedStep.alpha() == 0.0F);

    const FixedStep slow(kExactStep);
    CHECK(slow.stepSeconds() == kExactStep);
}

TEST_CASE("FixedStep::consume returns whole steps and keeps the rest", "[engine][step]") {
    FixedStep fixedStep(kExactStep);

    SECTION("a delta under one step runs nothing and carries over") {
        CHECK(fixedStep.consume(0.0625F) == 0);
        CHECK(fixedStep.alpha() == 0.5F);
        CHECK(fixedStep.consume(0.03125F) == 0);
        CHECK(fixedStep.alpha() == 0.75F);
        CHECK(fixedStep.consume(0.0625F) == 1); // 0.15625 held: one step and a quarter left
        CHECK(fixedStep.alpha() == 0.25F);
    }
    SECTION("an exact multiple leaves alpha at 0") {
        CHECK(fixedStep.consume(0.5F) == 4);
        CHECK(fixedStep.alpha() == 0.0F);
    }
    SECTION("a long frame runs several steps at once") {
        CHECK(fixedStep.consume(0.4375F) == 3);
        CHECK(fixedStep.alpha() == 0.5F);
    }
    SECTION("a zero delta changes nothing") {
        CHECK(fixedStep.consume(0.0625F) == 0);
        CHECK(fixedStep.consume(0.0F) == 0);
        CHECK(fixedStep.alpha() == 0.5F);
    }
}

TEST_CASE("FixedStep::alpha stays in [0, 1) whatever the frame rate", "[engine][step]") {
    for (const float frameSeconds : {1.0F / 30.0F, 1.0F / 60.0F, 1.0F / 144.0F, 1.0F / 1000.0F,
                                     engine::FrameTimer::kMaxDeltaSeconds}) {
        FixedStep fixedStep;
        for (int i = 0; i < 2000; ++i) {
            (void)fixedStep.consume(frameSeconds);
            const float alpha = fixedStep.alpha();
            const bool inRange = alpha >= 0.0F && alpha < 1.0F;
            if (!inRange) {
                FAIL_CHECK("alpha " << alpha << " at frame " << i << " of " << frameSeconds
                                    << " s");
                break;
            }
        }
    }
}

TEST_CASE("FixedStep runs the same steps per second at any frame rate", "[engine][step]") {
    // Two seconds of frames: 240 steps, give or take the one a float remainder can hold back.
    CHECK(std::abs(stepsOver(60, 1.0F / 30.0F) - 240) <= 1);
    CHECK(std::abs(stepsOver(120, 1.0F / 60.0F) - 240) <= 1);
    CHECK(std::abs(stepsOver(288, 1.0F / 144.0F) - 240) <= 1);
    CHECK(std::abs(stepsOver(2000, 1.0F / 1000.0F) - 240) <= 1);
}

TEST_CASE("FixedStep spreads the steps of a fast display over its frames", "[engine][step]") {
    // 144 fps is faster than the step: every frame runs none or one, never a burst.
    FixedStep fixedStep;
    int empty = 0;
    for (int i = 0; i < 144; ++i) {
        const int steps = fixedStep.consume(1.0F / 144.0F);
        CHECK(steps <= 1);
        empty += steps == 0 ? 1 : 0;
    }
    CHECK(std::abs(empty - 24) <= 1); // 144 frames, 120 steps
}

TEST_CASE("FixedStep under FrameTimer's clamp never runs more than six steps", "[engine][step]") {
    FixedStep fixedStep;
    for (int i = 0; i < 100; ++i) {
        CHECK(fixedStep.consume(engine::FrameTimer::kMaxDeltaSeconds) <=
              7); // six, plus a carried one
    }
    CHECK(std::abs(stepsOver(100, engine::FrameTimer::kMaxDeltaSeconds) - 600) <= 1);
}
