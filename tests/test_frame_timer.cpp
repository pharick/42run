// M2.1: engine::FrameTimer turns monotonic clock readings into clamped per-frame deltas.
// Pure arithmetic: the tests feed it numbers in place of Platform::now().

#include "engine/time/frame_timer.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdint>

using engine::FrameTimer;

namespace {
constexpr double kStart = 1234.5; // an arbitrary clock reading, not zero on purpose
} // namespace

TEST_CASE("FrameTimer starts at rest", "[engine][timer]") {
    const FrameTimer timer(kStart);
    CHECK(timer.lastDeltaSeconds() == 0.0F);
    CHECK(timer.elapsedSeconds() == 0.0);
    CHECK(timer.frameCount() == 0);
}

TEST_CASE("FrameTimer::tick returns the time since the previous tick", "[engine][timer]") {
    FrameTimer timer(kStart);

    const float first = timer.tick(kStart + 0.016);
    CHECK_THAT(first, Catch::Matchers::WithinAbs(0.016, 1e-6));
    CHECK(timer.lastDeltaSeconds() == first);
    CHECK(timer.frameCount() == 1);

    // Deltas are between consecutive ticks, not since the start.
    const float second = timer.tick(kStart + 0.040);
    CHECK_THAT(second, Catch::Matchers::WithinAbs(0.024, 1e-6));
    CHECK(timer.lastDeltaSeconds() == second);
    CHECK(timer.frameCount() == 2);

    // A tick at the same instant is a zero-length frame, still counted.
    CHECK(timer.tick(kStart + 0.040) == 0.0F);
    CHECK(timer.frameCount() == 3);
}

TEST_CASE("FrameTimer clamps long frames to kMaxDeltaSeconds", "[engine][timer]") {
    FrameTimer timer(kStart);
    STATIC_CHECK(FrameTimer::kMaxDeltaSeconds == 1.0F / 20.0F);

    SECTION("a hitch, a window drag or a debugger pause") {
        CHECK(timer.tick(kStart + 0.5) == FrameTimer::kMaxDeltaSeconds);
        CHECK(timer.tick(kStart + 60.0) == FrameTimer::kMaxDeltaSeconds);
    }
    SECTION("exactly at the limit is not clamped") {
        CHECK_THAT(
            timer.tick(kStart + static_cast<double>(FrameTimer::kMaxDeltaSeconds)),
            Catch::Matchers::WithinAbs(static_cast<double>(FrameTimer::kMaxDeltaSeconds), 1e-6));
    }
    SECTION("the clamp slows the game down instead of skipping: elapsed stays unclamped") {
        (void)timer.tick(kStart + 0.5);
        CHECK(timer.lastDeltaSeconds() == FrameTimer::kMaxDeltaSeconds);
        CHECK_THAT(timer.elapsedSeconds(), Catch::Matchers::WithinAbs(0.5, 1e-9));
    }
}

TEST_CASE("FrameTimer never reports a negative delta", "[engine][timer]") {
    FrameTimer timer(kStart);
    (void)timer.tick(kStart + 1.0);

    // A clock that steps backwards (sleep/wake, NTP-style resync) must not run physics in reverse.
    CHECK(timer.tick(kStart + 0.2) == 0.0F);
    CHECK(timer.lastDeltaSeconds() == 0.0F);
    // ...and the timer resyncs to the new reading rather than waiting to catch up.
    CHECK_THAT(timer.tick(kStart + 0.21), Catch::Matchers::WithinAbs(0.01, 1e-6));
}

TEST_CASE("FrameTimer::elapsedSeconds tracks wall time from construction to the last tick",
          "[engine][timer]") {
    FrameTimer timer(kStart);
    double now = kStart;
    for (int i = 0; i < 100; ++i) {
        now += 0.1; // ten seconds at 10 fps, every frame clamped
        (void)timer.tick(now);
    }
    CHECK(timer.frameCount() == 100);
    CHECK_THAT(timer.elapsedSeconds(), Catch::Matchers::WithinAbs(10.0, 1e-6));
    // Game time advanced only 100 * kMaxDeltaSeconds = 5 s: the game ran at half speed,
    // consistently.
}

TEST_CASE("FrameTimer keeps precision on a clock that has run for days", "[engine][timer]") {
    constexpr double kFourDays = 4.0 * 24.0 * 3600.0;
    FrameTimer timer(kFourDays);
    const float dt = timer.tick(kFourDays + (1.0 / 120.0));
    // The subtraction happens in double; only the result is narrowed to float.
    CHECK_THAT(dt, Catch::Matchers::WithinAbs(1.0 / 120.0, 1e-6));
    CHECK(timer.frameCount() == std::uint64_t{1});
}

TEST_CASE("FrameTimer::frameLimitReached counts ticks against --frames", "[engine][timer]") {
    SECTION("no limit by default") {
        engine::FrameTimer timer(0.0);
        for (int i = 0; i < 1000; ++i) {
            (void)timer.tick(static_cast<double>(i) * 0.016);
        }
        CHECK_FALSE(timer.frameLimitReached());
    }
    SECTION("a negative limit means no limit") {
        engine::FrameTimer timer(0.0, -5);
        (void)timer.tick(0.016);
        CHECK_FALSE(timer.frameLimitReached());
    }
    SECTION("limit 0 is reached before the first tick") {
        const engine::FrameTimer timer(0.0, 0);
        CHECK(timer.frameLimitReached());
    }
    SECTION("limit N flips after exactly N ticks") {
        engine::FrameTimer timer(0.0, 3);
        CHECK_FALSE(timer.frameLimitReached());
        (void)timer.tick(0.016);
        (void)timer.tick(0.032);
        CHECK_FALSE(timer.frameLimitReached());
        (void)timer.tick(0.048);
        CHECK(timer.frameLimitReached());
        (void)timer.tick(0.064); // stays reached
        CHECK(timer.frameLimitReached());
    }
}
