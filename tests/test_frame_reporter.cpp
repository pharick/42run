// app/frame_reporter: the once-a-second stats line, driven by hand-fed clock readings. Pins the
// cadence, the counter reset, the arithmetic over the *actual* elapsed time and the exact text
// shape the smoke run shows ("8.87313 ms/frame (112.7 fps), submitted 329, ...").
#include "app/frame_reporter.hpp"
#include "engine/render/frame_stats.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <optional>
#include <string>

using app::FrameReporter;
using engine::FrameStats;

namespace {

constexpr FrameStats kStats{.submitted = 329, .drawCalls = 331, .blendedDraws = 12, .vaoBinds = 5};

} // namespace

TEST_CASE("FrameReporter stays quiet until an interval has elapsed", "[app][reporter]") {
    STATIC_CHECK(FrameReporter::kIntervalSeconds == 1.0);
    FrameReporter reporter(0.0);
    for (int i = 1; i < 10; ++i) {
        INFO("tick " << i);
        CHECK_FALSE(reporter.tick(0.1 * i, kStats).has_value());
    }
}

TEST_CASE("FrameReporter reports at the interval with the frames it saw", "[app][reporter]") {
    FrameReporter reporter(0.0);
    for (int i = 1; i < 10; ++i) {
        (void)reporter.tick(0.1 * i, kStats);
    }
    // Tenth frame lands exactly on the interval: 10 frames over 1 s.
    const std::optional<std::string> line = reporter.tick(1.0, kStats);
    REQUIRE(line.has_value());
    CHECK(line.value_or("") ==
          "100 ms/frame (10 fps), submitted 329, draws 331, blended draws 12, vao binds 5");
}

TEST_CASE("FrameReporter uses the actual elapsed time, not the nominal interval",
          "[app][reporter]") {
    // Two slow frames spanning 1.5 s: 750 ms/frame, 1.33 fps. A reporter that divided the
    // nominal 1 s by the frame count would say 500.
    FrameReporter reporter(0.0);
    CHECK_FALSE(reporter.tick(0.5, kStats).has_value());
    const std::optional<std::string> line = reporter.tick(1.5, kStats);
    REQUIRE(line.has_value());
    CHECK(line.value_or("") ==
          "750 ms/frame (1.33333 fps), submitted 329, draws 331, blended draws 12, vao binds 5");
}

TEST_CASE("FrameReporter resets after each report", "[app][reporter]") {
    FrameReporter reporter(0.0);
    REQUIRE(reporter.tick(1.0, kStats).has_value()); // one frame, one second
    CHECK_FALSE(reporter.tick(1.5, kStats).has_value());
    const std::optional<std::string> line = reporter.tick(2.0, kStats);
    REQUIRE(line.has_value());
    // Two frames since the last report, over the second since it.
    CHECK(line.value_or("").starts_with("500 ms/frame (2 fps)"));
}

TEST_CASE("FrameReporter prints the stats of the frame that triggered the line",
          "[app][reporter]") {
    FrameReporter reporter(0.0);
    (void)reporter.tick(0.5, FrameStats{.submitted = 1, .drawCalls = 1, .vaoBinds = 1});
    const std::optional<std::string> line = reporter.tick(
        1.0, FrameStats{.submitted = 7, .drawCalls = 8, .blendedDraws = 3, .vaoBinds = 2});
    REQUIRE(line.has_value());
    CHECK(line.value_or("").ends_with("submitted 7, draws 8, blended draws 3, vao binds 2"));
}
