#pragma once

#include "engine/math/vec.hpp"

namespace engine {

struct DirectionalLight {
    // unit, world-space, points from the surface toward the light source
    math::Vec3 direction;
};

inline constexpr DirectionalLight kDefaultLight{
    .direction =
        math::Vec3{.x = 0.3995F, .y = 0.7990F, .z = 0.4494F}}; // normalized (0.4, 0.8, 0.45)
inline constexpr float kRampShadowBelow = 0.25F;
inline constexpr float kRampLitAbove = 0.65F;
inline constexpr float kRampShadow = 0.35F;
inline constexpr float kRampMid = 0.7F;
inline constexpr float kRampLit = 1.0F;

// mirrors mesh.frag toon shading ramp
[[nodiscard]] constexpr float toonRamp(float lambert) noexcept {
    if (lambert < kRampShadowBelow) {
        return kRampShadow;
    }
    if (lambert < kRampLitAbove) {
        return kRampMid;
    }
    return kRampLit;
}

} // namespace engine
