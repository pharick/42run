// M4.15c: math::Spring, the critically damped spring behind the runner's landing dip and its
// lean into a lane change. Header-only, no GL.

#include "engine/math/spring.hpp"
#include "engine/math/transform.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

using Catch::Matchers::WithinAbs;
using math::Spring;

namespace {

// The spring's own equation, solved by hand: an offset x0 and a velocity v0 against a target at
// rest decay as (x0 + (v0 + rate * x0) * t) * exp(-rate * t).
double analytic(double x0, double v0, double rate, double t) {
    return (x0 + ((v0 + (rate * x0)) * t)) * std::exp(-rate * t);
}

// A spring stepped `steps` times of `dt` toward `target`.
Spring stepped(Spring spring, float target, float rate, float dt, int steps) {
    for (int i = 0; i < steps; ++i) {
        spring.update(target, rate, dt);
    }
    return spring;
}

} // namespace

TEST_CASE("Spring: a new one is at rest at zero", "[engine][math][spring]") {
    const Spring spring;
    CHECK(spring.value == 0.0F);
    CHECK(spring.velocity == 0.0F);
    // And stays there: nothing pulls it.
    const Spring later = stepped(spring, 0.0F, 30.0F, 1.0F / 60.0F, 100);
    CHECK(later.value == 0.0F);
    CHECK(later.velocity == 0.0F);
}

TEST_CASE("Spring::update follows the spring's equation exactly", "[engine][math][spring]") {
    const float rate = GENERATE(5.0F, 20.0F, 30.0F);
    const float dt = GENERATE(1.0F / 30.0F, 1.0F / 120.0F, 0.25F);
    INFO("rate " << rate << " dt " << dt);

    SECTION("from rest, off the target") {
        Spring spring{.value = 2.0F};
        double t = 0.0;
        for (int i = 0; i < 8; ++i) {
            spring.update(0.5F, rate, dt);
            t += static_cast<double>(dt);
            const double want = 0.5 + analytic(1.5, 0.0, static_cast<double>(rate), t);
            CHECK_THAT(spring.value, WithinAbs(want, 2e-5));
        }
    }
    SECTION("moving, on the target") {
        Spring spring{.velocity = -3.0F};
        double t = 0.0;
        for (int i = 0; i < 8; ++i) {
            spring.update(0.0F, rate, dt);
            t += static_cast<double>(dt);
            CHECK_THAT(spring.value,
                       WithinAbs(analytic(0.0, -3.0, static_cast<double>(rate), t), 2e-5));
        }
    }
}

TEST_CASE("Spring: the same motion at every frame rate", "[engine][math][spring]") {
    // One sixth of a second, a time every rate below reaches in whole steps: 5 at 30 Hz, 10 at
    // 60, 20 at 120, 24 at 144.
    const float rate = 20.0F;
    const Spring start{.value = 1.0F, .velocity = -4.0F};
    const Spring at30 = stepped(start, 0.25F, rate, 1.0F / 30.0F, 5);
    for (const auto& [hz, steps] :
         {std::pair{60.0F, 10}, std::pair{120.0F, 20}, std::pair{144.0F, 24}, std::pair{6.0F, 1}}) {
        INFO(hz << " Hz");
        const Spring other = stepped(start, 0.25F, rate, 1.0F / hz, steps);
        CHECK_THAT(other.value, WithinAbs(static_cast<double>(at30.value), 1e-5));
        CHECK_THAT(other.velocity, WithinAbs(static_cast<double>(at30.velocity), 1e-4));
    }
    // An explicit Euler step would not agree: this is the point of the exact one.
    Spring euler = start;
    for (int i = 0; i < 5; ++i) {
        const float dt = 1.0F / 30.0F;
        const float acceleration =
            (-rate * rate * (euler.value - 0.25F)) - (2.0F * rate * euler.velocity);
        euler.value += euler.velocity * dt;
        euler.velocity += acceleration * dt;
    }
    CHECK(std::fabs(euler.value - at30.value) > 0.01F);
}

TEST_CASE("Spring: it reaches a still target and never swings past it", "[engine][math][spring]") {
    const float rate = 20.0F;
    const float dt = 1.0F / 120.0F;

    SECTION("from rest it only ever closes the gap") {
        Spring spring{.value = -1.0F};
        float last = spring.value;
        for (int i = 0; i < 240; ++i) {
            spring.update(3.0F, rate, dt);
            CHECK(spring.value >= last); // monotone
            CHECK(spring.value <= 3.0F); // and not past it
            last = spring.value;
        }
        CHECK_THAT(spring.value, WithinAbs(3.0, 1e-4));
        CHECK_THAT(spring.velocity, WithinAbs(0.0, 1e-3));
    }
    SECTION("within 2 % after 6 / rate seconds, as the comment says") {
        const Spring spring = stepped(Spring{.value = 1.0F}, 0.0F, rate, 6.0F / rate / 36.0F, 36);
        CHECK(spring.value < 0.02F);
        CHECK(spring.value > 0.0F);
    }
    SECTION("a target that moves is followed with a lag") {
        Spring spring;
        float target = 0.0F;
        for (int i = 0; i < 120; ++i) {
            target += 1.0F * dt; // 1 unit a second
            spring.update(target, rate, dt);
            CHECK(spring.value <= target);
        }
        // The steady lag behind a ramp is 2 / rate of its speed.
        CHECK_THAT(target - spring.value, WithinAbs(2.0 / static_cast<double>(rate), 5e-3));
    }
}

TEST_CASE("Spring::kick pushes the value a chosen distance and lets it come back",
          "[engine][math][spring]") {
    const float rate = 30.0F;
    const float peak = 0.06F;

    SECTION("from rest the peak is the one asked for, 1 / rate seconds later") {
        Spring spring;
        spring.kick(peak, rate);
        CHECK(spring.value == 0.0F); // a push, not a jump
        CHECK(spring.velocity > 0.0F);
        float highest = 0.0F;
        float when = 0.0F;
        const float dt = 1.0F / 3000.0F;
        for (int i = 1; i <= 1500; ++i) {
            spring.update(0.0F, rate, dt);
            if (spring.value > highest) {
                highest = spring.value;
                when = static_cast<float>(i) * dt;
            }
            CHECK(spring.value >= -1e-6F); // it comes back and does not dip below
        }
        CHECK_THAT(highest, WithinAbs(static_cast<double>(peak), 1e-4));
        CHECK_THAT(when, WithinAbs(1.0 / static_cast<double>(rate), 1e-3));
        CHECK(spring.value < 1e-4F); // half a second on: home
    }
    SECTION("the same at 30, 60 and 144 frames a second") {
        Spring kicked;
        kicked.kick(peak, rate);
        const Spring at30 = stepped(kicked, 0.0F, rate, 1.0F / 30.0F, 5);
        const Spring at60 = stepped(kicked, 0.0F, rate, 1.0F / 60.0F, 10);
        const Spring at144 = stepped(kicked, 0.0F, rate, 1.0F / 144.0F, 24);
        CHECK_THAT(at60.value, WithinAbs(static_cast<double>(at30.value), 1e-6));
        CHECK_THAT(at144.value, WithinAbs(static_cast<double>(at30.value), 1e-6));
    }
    SECTION("a negative peak pushes the other way; two kicks add") {
        Spring spring;
        spring.kick(-peak, rate);
        CHECK(spring.velocity < 0.0F);
        spring.kick(peak, rate);
        CHECK_THAT(spring.velocity, WithinAbs(0.0, 1e-6));
    }
}

TEST_CASE("Spring: degenerate steps do no harm", "[engine][math][spring]") {
    SECTION("no time: nothing moves") {
        Spring spring{.value = 1.0F, .velocity = 2.0F};
        spring.update(5.0F, 20.0F, 0.0F);
        CHECK(spring.value == 1.0F);
        CHECK(spring.velocity == 2.0F);
    }
    SECTION("a very long step lands on the target, with no blow-up") {
        Spring spring{.value = 1.0F, .velocity = 200.0F};
        spring.update(5.0F, 20.0F, 100.0F);
        CHECK_THAT(spring.value, WithinAbs(5.0, 1e-5));
        CHECK_THAT(spring.velocity, WithinAbs(0.0, 1e-5));
        CHECK(std::isfinite(spring.value));
    }
}

TEST_CASE("smoothstep: the S-curve the pose blends go through", "[engine][math]") {
    STATIC_CHECK(math::smoothstep(0.0F) == 0.0F);
    STATIC_CHECK(math::smoothstep(1.0F) == 1.0F);
    STATIC_CHECK(math::smoothstep(0.5F) == 0.5F);
    STATIC_CHECK(math::smoothstep(0.25F) == 0.15625F);
    STATIC_CHECK(math::smoothstep(-3.0F) == 0.0F); // clamped
    STATIC_CHECK(math::smoothstep(7.0F) == 1.0F);
    // Flat at both ends, steepest in the middle, and never going back.
    CHECK(math::smoothstep(0.01F) < 0.001F);
    CHECK(math::smoothstep(0.99F) > 0.999F);
    float last = 0.0F;
    for (int i = 1; i <= 100; ++i) {
        const float now = math::smoothstep(static_cast<float>(i) / 100.0F);
        CHECK(now >= last);
        last = now;
    }
    // Symmetric about the middle.
    CHECK_THAT(math::smoothstep(0.3F) + math::smoothstep(0.7F), WithinAbs(1.0, 1e-6));
}
