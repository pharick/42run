// M4.11 / M4.10b: game::skyAt, the one function the day turns on. A time of day, 0 midnight to
// 1 with 0.5 noon, gives the sky's three colors and the outside light level together, so the
// sky, the fog (the horizon color) and the daylight cannot drift apart. Pure logic.

#include "engine/math/vec.hpp"
#include "game/world/sky.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using game::skyAt;
using game::SkyState;
using game::SkyTuning;

namespace {

// The four keyframes, by the time they sit at.
constexpr float kMidnight = 0.0F;
constexpr float kDawn = 0.25F;
constexpr float kNoon = 0.5F;
constexpr float kDusk = 0.75F;

float brightness(const math::Vec3& color) {
    return (color.x + color.y + color.z) / 3.0F;
}

bool near3(const math::Vec3& a, const math::Vec3& b, float tolerance = 1e-5F) {
    return std::fabs(a.x - b.x) <= tolerance && std::fabs(a.y - b.y) <= tolerance &&
           std::fabs(a.z - b.z) <= tolerance;
}

bool same(const SkyState& a, const SkyState& b, float tolerance = 1e-5F) {
    return near3(a.colors.zenith, b.colors.zenith, tolerance) &&
           near3(a.colors.horizon, b.colors.horizon, tolerance) &&
           near3(a.colors.ground, b.colors.ground, tolerance) &&
           std::fabs(a.outside - b.outside) <= tolerance;
}

// The largest change of any channel or of the outside level between two states.
float step(const SkyState& a, const SkyState& b) {
    float worst = std::fabs(a.outside - b.outside);
    for (const auto& [p, q] : {std::pair{a.colors.zenith, b.colors.zenith},
                               std::pair{a.colors.horizon, b.colors.horizon},
                               std::pair{a.colors.ground, b.colors.ground}}) {
        worst = std::max({worst, std::fabs(p.x - q.x), std::fabs(p.y - q.y), std::fabs(p.z - q.z)});
    }
    return worst;
}

} // namespace

TEST_CASE("SkyTuning defaults: a four-minute day that starts mid-morning", "[game][sky]") {
    STATIC_CHECK(SkyTuning{}.dayLength == 240.0F);
    STATIC_CHECK(SkyTuning{}.startTime == 0.35F);
    // Between dawn and noon: a run opens in daylight, on the way up.
    STATIC_CHECK(SkyTuning{}.startTime > kDawn);
    STATIC_CHECK(SkyTuning{}.startTime < kNoon);
    SUCCEED();
}

TEST_CASE("skyAt: the outside light is full at noon and never out at night", "[game][sky]") {
    CHECK(skyAt(kNoon).outside == 1.0F);
    CHECK(skyAt(kMidnight).outside == 0.25F);
    CHECK(skyAt(kDawn).outside == skyAt(kDusk).outside);
    CHECK(skyAt(kDawn).outside > skyAt(kMidnight).outside);
    CHECK(skyAt(kDawn).outside < skyAt(kNoon).outside);

    // The outdoor chunks have no lamps: the darkest hour must stay above a closed room's floor
    // (LightTuning::floor, 0.15) or the plaza at night would be unreadable.
    float darkest = 1.0F;
    float brightest = 0.0F;
    for (int i = 0; i < 1000; ++i) {
        const float outside = skyAt(static_cast<float>(i) / 1000.0F).outside;
        darkest = std::min(darkest, outside);
        // `outside` first: MSVC names std::max's parameters _Left and _Right, and clang-tidy
        // reads the "right" in `brightest` as a swapped pair.
        brightest = std::max(outside, brightest);
        CHECK(outside >= 0.0F);
        CHECK(outside <= 1.0F);
    }
    CHECK(darkest == 0.25F);
    CHECK(brightest == 1.0F);
    CHECK(darkest > 0.15F);
}

// M4.11b: the skyline's windows. They are a field of the sky's colors, so the view hands them
// to the renderer with the rest.
TEST_CASE("skyAt: the skyline's windows are dark at noon, lit at midnight, coming on at dusk",
          "[game][sky]") {
    CHECK(skyAt(kNoon).colors.skylineLights == 0.0F);
    CHECK(skyAt(kMidnight).colors.skylineLights == 1.0F);
    CHECK(skyAt(kDusk).colors.skylineLights > 0.0F); // the first ones are on
    CHECK(skyAt(kDusk).colors.skylineLights < 0.5F);
    CHECK(skyAt(kDawn).colors.skylineLights == skyAt(kDusk).colors.skylineLights);

    // In 0..1 at every hour; never brighter in the afternoon than later that evening.
    float before = skyAt(kNoon).colors.skylineLights;
    bool onlyRises = true;
    for (int i = 0; i <= 500; ++i) {
        const float lights = skyAt(kNoon + (static_cast<float>(i) / 1000.0F)).colors.skylineLights;
        CHECK(lights >= 0.0F);
        CHECK(lights <= 1.0F);
        onlyRises = onlyRises && lights >= before;
        before = lights;
    }
    CHECK(onlyRises);
    // Blended like the colors: half way from dusk to midnight is half way between the two.
    const float half = skyAt(0.5F * (kDusk + 1.0F)).colors.skylineLights;
    CHECK_THAT(half,
               Catch::Matchers::WithinAbs(
                   0.5 * (static_cast<double>(skyAt(kDusk).colors.skylineLights) + 1.0), 1e-5));
    // And they follow the dark: more light outside, fewer windows.
    CHECK(skyAt(kMidnight).outside < skyAt(kDusk).outside);
}

TEST_CASE("skyAt: the colors read as a sky at each keyframe", "[game][sky]") {
    const SkyState night = skyAt(kMidnight);
    const SkyState dawn = skyAt(kDawn);
    const SkyState noon = skyAt(kNoon);
    const SkyState dusk = skyAt(kDusk);

    SECTION("every channel of every color is a color, all day") {
        for (int i = 0; i < 400; ++i) {
            const SkyState s = skyAt(static_cast<float>(i) / 400.0F);
            for (const math::Vec3& c : {s.colors.zenith, s.colors.horizon, s.colors.ground}) {
                CHECK(std::min({c.x, c.y, c.z}) >= 0.0F);
                CHECK(std::max({c.x, c.y, c.z}) <= 1.0F);
            }
        }
    }
    SECTION("noon is blue above and pale at the horizon") {
        CHECK(noon.colors.zenith.z > noon.colors.zenith.x); // blue over red
        CHECK(brightness(noon.colors.horizon) > brightness(noon.colors.zenith));
    }
    SECTION("dawn and dusk burn at the horizon") {
        CHECK(dawn.colors.horizon.x > dawn.colors.horizon.z); // red over blue
        CHECK(dusk.colors.horizon.x > dusk.colors.horizon.z);
        CHECK(dusk.colors.horizon.x > noon.colors.horizon.x);
    }
    SECTION("night is the darkest sky, noon the brightest") {
        for (const SkyState& other : {dawn, noon, dusk}) {
            CHECK(brightness(night.colors.zenith) < brightness(other.colors.zenith));
            CHECK(brightness(night.colors.horizon) < brightness(other.colors.horizon));
        }
        CHECK(brightness(noon.colors.zenith) >= brightness(dawn.colors.zenith));
    }
    SECTION("the horizon, which is the fog color, is never black: far geometry stays a shape") {
        for (int i = 0; i < 400; ++i) {
            CHECK(brightness(skyAt(static_cast<float>(i) / 400.0F).colors.horizon) > 0.05F);
        }
    }
}

TEST_CASE("skyAt blends neighbours linearly", "[game][sky]") {
    SECTION("halfway between two keyframes is their mean, in every field") {
        for (const auto& [from, to] :
             {std::pair{kMidnight, kDawn}, std::pair{kDawn, kNoon}, std::pair{kNoon, kDusk}}) {
            const SkyState a = skyAt(from);
            const SkyState b = skyAt(to);
            const SkyState mid = skyAt((from + to) * 0.5F);
            INFO("between " << from << " and " << to);
            CHECK_THAT(mid.outside, Catch::Matchers::WithinAbs(
                                        static_cast<double>((a.outside + b.outside) * 0.5F), 1e-5));
            CHECK(near3(mid.colors.zenith, math::lerp(a.colors.zenith, b.colors.zenith, 0.5F)));
            CHECK(near3(mid.colors.horizon, math::lerp(a.colors.horizon, b.colors.horizon, 0.5F)));
            CHECK(near3(mid.colors.ground, math::lerp(a.colors.ground, b.colors.ground, 0.5F)));
        }
    }
    SECTION("the shipped start time: 40% of the way from dawn to noon") {
        const SkyState start = skyAt(SkyTuning{}.startTime);
        CHECK_THAT(start.outside, Catch::Matchers::WithinAbs(0.76, 1e-5));
        CHECK(near3(start.colors.horizon,
                    math::lerp(skyAt(kDawn).colors.horizon, skyAt(kNoon).colors.horizon, 0.4F)));
    }
    SECTION("the outside level rises all morning and falls all afternoon") {
        float previous = skyAt(0.0F).outside;
        for (int i = 1; i <= 500; ++i) {
            const float outside = skyAt(static_cast<float>(i) / 1000.0F).outside;
            CHECK(outside >= previous);
            previous = outside;
        }
        for (int i = 501; i < 1000; ++i) {
            const float outside = skyAt(static_cast<float>(i) / 1000.0F).outside;
            CHECK(outside <= previous);
            previous = outside;
        }
    }
}

TEST_CASE("skyAt wraps: dusk runs into midnight, and 1 is 0 again", "[game][sky]") {
    SECTION("the last quarter blends dusk into night; it does not jump at 0.75") {
        const SkyState dusk = skyAt(kDusk);
        const SkyState night = skyAt(kMidnight);
        const SkyState late = skyAt(0.9F); // 60% of the way from dusk to midnight
        CHECK_THAT(late.outside, Catch::Matchers::WithinAbs(0.39, 1e-5));
        CHECK(near3(late.colors.horizon,
                    math::lerp(dusk.colors.horizon, night.colors.horizon, 0.6F), 1e-4F));
        CHECK(same(
            skyAt(0.875F),
            SkyState{
                .colors = {.zenith = math::lerp(dusk.colors.zenith, night.colors.zenith, 0.5F),
                           .horizon = math::lerp(dusk.colors.horizon, night.colors.horizon, 0.5F),
                           .ground = math::lerp(dusk.colors.ground, night.colors.ground, 0.5F)},
                .outside = (dusk.outside + night.outside) * 0.5F}));
    }
    SECTION("no step anywhere in the day: a thousandth of a day moves nothing by much") {
        // The steepest slope is a channel going 0.7 over a quarter day: 0.0028 per thousandth.
        float worst = 0.0F;
        for (int i = 0; i < 1000; ++i) {
            const float t = static_cast<float>(i) / 1000.0F;
            worst = std::max(worst, step(skyAt(t), skyAt(t + 0.001F)));
        }
        CHECK(worst < 0.004F);
        // And across midnight itself, where a missed wrap would flash.
        CHECK(step(skyAt(0.9999F), skyAt(0.0F)) < 0.001F);
        CHECK(step(skyAt(0.9999F), skyAt(1.0001F)) < 0.001F);
    }
    SECTION("whole days cancel: t, t + 1, t + 7 and t - 1 are the same sky") {
        for (const float t : {0.0F, 0.1F, 0.25F, 0.35F, 0.5F, 0.74F, 0.75F, 0.9F}) {
            INFO("t " << t);
            const SkyState base = skyAt(t);
            CHECK(same(skyAt(t + 1.0F), base, 1e-4F));
            CHECK(same(skyAt(t + 7.0F), base, 1e-3F));
            CHECK(same(skyAt(t - 1.0F), base, 1e-4F));
        }
        CHECK(same(skyAt(1.0F), skyAt(0.0F)));
        CHECK(same(skyAt(-0.1F), skyAt(0.9F), 1e-4F));
    }
    SECTION("a time a hair under zero is midnight, not an index past the table") {
        CHECK(same(skyAt(-1.0e-9F), skyAt(0.0F), 1e-4F));
        CHECK(same(skyAt(-0.0F), skyAt(0.0F)));
    }
}
