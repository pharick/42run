#pragma once

#include "engine/math/vec.hpp"

namespace engine {

/** One directional light. */
struct DirectionalLight {
    math::Vec3 direction; // unit, world space, from the surface toward the light
};

inline constexpr DirectionalLight kDefaultLight{
    .direction = math::Vec3(0.3995F, 0.7990F, 0.4494F)}; // normalized (0.4, 0.8, 0.45)
/**
 * The toon ramp: lambert below kRampShadowBelow gives kRampShadow, below kRampLitAbove kRampMid,
 * else kRampLit.
 */
inline constexpr float kRampShadowBelow = 0.25F;
inline constexpr float kRampLitAbove = 0.65F;
inline constexpr float kRampShadow = 0.35F;
inline constexpr float kRampMid = 0.7F;
inline constexpr float kRampLit = 1.0F;

/** Mirrors the toon ramp in objects.frag; `lambert` is the clamped n.l. */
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
