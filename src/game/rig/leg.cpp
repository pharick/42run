#include "game/rig/leg.hpp"

#include "engine/math/constants.hpp"
#include "engine/math/transform.hpp"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kMinReach{1.0e-3F}; // m, the shortest hip-to-ankle line solveLeg accepts

} // namespace

LegAngles solveLeg(float thighLength, float shinLength, float forward, float down) noexcept {
    // The hip, the knee and the ankle are a triangle with two known sides. A point out of reach
    // shortens the third side to a straight leg; a point at the hip itself keeps it above zero.
    const float reach = std::clamp(std::hypot(forward, down), kMinReach, thighLength + shinLength);

    // The law of cosines, twice: the inner angle at the knee, and the angle at the hip between
    // the thigh and the line to the ankle. The clamps keep a float a hair outside [-1, 1] from
    // turning into NaN.
    const float atKnee = std::acos(
        std::clamp(((thighLength * thighLength) + (shinLength * shinLength) - (reach * reach)) /
                       (2.0F * thighLength * shinLength),
                   -1.0F, 1.0F));
    const float atHip = std::acos(
        std::clamp(((thighLength * thighLength) + (reach * reach) - (shinLength * shinLength)) /
                       (2.0F * thighLength * reach),
                   -1.0F, 1.0F));

    // The line to the ankle, from straight down and positive back. The knee points forward, so
    // the thigh is ahead of that line; a straight leg has an inner angle of pi and no bend.
    const float line = std::atan2(-forward, down);
    return {.thigh = line - atHip, .knee = math::kPi - atKnee};
}

StridePoint strideAt(float u, float strideLength, float contactLength) noexcept {
    const float contact = contactLength / strideLength; // the share of the cycle planted
    const float half = contactLength / 2.0F;
    if (u < contact) {
        // The hips pass over the foot at the ground speed, so against the hips the foot moves
        // back by the distance covered. The slope is the stride, exactly.
        return {.forward = half - (strideLength * u)};
    }
    const float t = (u - contact) / (1.0F - contact);
    const float ease = math::smoothstep(t);
    const float speed = -strideLength * (1.0F - contact); // m per unit t
    return {
        .forward = (half * ((2.0F * ease) - 1.0F)) + (speed * (t - ease)),
        .arc = std::sin(math::kPi * t),
    };
}

} // namespace game
