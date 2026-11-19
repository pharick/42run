#include "game/world/sky.hpp"

#include "engine/math/vec.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace game {

namespace {

/** The sky at one fixed time of day; skyAt blends neighbours. */
struct SkyKeyframe {
    SkyState state;
    float timeOfDay{0.0F}; // 0 midnight to 1, 0.5 noon
};

constexpr SkyState kMidnight{
    .colors =
        {
            .zenith = math::Vec3(0.02F, 0.03F, 0.08F),
            .horizon = math::Vec3(0.08F, 0.10F, 0.18F),
            .ground = math::Vec3(0.03F, 0.03F, 0.05F),
            .skylineLights = 1.0F,
        },
    .outside = 0.25F,
};

constexpr SkyState kDawn{
    .colors =
        {
            .zenith = math::Vec3(0.25F, 0.35F, 0.60F),
            .horizon = math::Vec3(0.95F, 0.60F, 0.40F),
            .ground = math::Vec3(0.30F, 0.25F, 0.25F),
            .skylineLights = 0.25F,
        },
    .outside = 0.60F,
};

constexpr SkyState kNoon{
    .colors =
        {
            .zenith = math::Vec3(0.20F, 0.45F, 0.85F),
            .horizon = math::Vec3(0.70F, 0.85F, 0.95F),
            .ground = math::Vec3(0.45F, 0.48F, 0.50F),
            .skylineLights = 0.0F,
        },
    .outside = 1.00F,
};

constexpr SkyState kDusk{
    .colors =
        {
            .zenith = math::Vec3(0.20F, 0.20F, 0.45F),
            .horizon = math::Vec3(0.95F, 0.45F, 0.25F),
            .ground = math::Vec3(0.25F, 0.18F, 0.20F),
            .skylineLights = 0.25F,
        },
    .outside = 0.60F,
};

constexpr std::array<SkyKeyframe, 4> kSkyKeyframes{
    SkyKeyframe(kMidnight, 0.0F),
    SkyKeyframe(kDawn, 0.25F),
    SkyKeyframe(kNoon, 0.5F),
    SkyKeyframe(kDusk, 0.75F),
};

} // namespace

SkyState skyAt(float timeOfDay) noexcept {
    const float t = timeOfDay - std::floor(timeOfDay); // wrap around 0-1
    const SkyKeyframe* prev = &kSkyKeyframes.back();
    const SkyKeyframe* next = &kSkyKeyframes.front();
    for (std::size_t i = 0; i < kSkyKeyframes.size(); ++i) {
        if (t < kSkyKeyframes[i].timeOfDay) {
            next = &kSkyKeyframes[i];
            prev = &kSkyKeyframes[(i + kSkyKeyframes.size() - 1) % kSkyKeyframes.size()];
            break;
        }
    }
    float dt = next->timeOfDay - prev->timeOfDay;
    if (dt <= 0.0F) {
        dt += 1.0F; // wrap around midnight
    }
    const float alpha = t - prev->timeOfDay;
    const float blend = alpha / dt;
    return {
        .colors =
            {
                .zenith = math::lerp(prev->state.colors.zenith, next->state.colors.zenith, blend),
                .horizon =
                    math::lerp(prev->state.colors.horizon, next->state.colors.horizon, blend),
                .ground = math::lerp(prev->state.colors.ground, next->state.colors.ground, blend),
                .skylineLights =
                    prev->state.colors.skylineLights +
                    ((next->state.colors.skylineLights - prev->state.colors.skylineLights) * blend),
            },
        .outside = prev->state.outside + ((next->state.outside - prev->state.outside) * blend),
    };
}

} // namespace game
