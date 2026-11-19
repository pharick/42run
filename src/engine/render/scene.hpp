#pragma once

#include "engine/math/vec.hpp"

namespace engine {

/** A stretch of the world along z with one brightness; its edges blend over kBrightnessBlend. */
struct BrightnessZone {
    float zStart{0.0F}; // m, far edge (-z side)
    float zEnd{0.0F};   // m, near edge
    float value{1.0F};  // 1 full sun; scales the lit term, not emissive swatches
};

/** A point light for the next endFrame, world space. */
struct PointLight {
    math::Vec3 position; // m
    math::Vec3 color;    // linear rgb, intensity folded in
    float radius{0.0F};  // m, reach
};

/**
 * The sky's three colors, linear rgb; the horizon is also the fog color. The skyline on the
 * horizon takes its colors from them, and its windows glow by `skylineLights`.
 */
struct Sky {
    math::Vec3 zenith;         // straight up
    math::Vec3 horizon;        // at eye level
    math::Vec3 ground;         // below the horizon
    float skylineLights{0.0F}; // 0 by day, 1 at night
};

/** What the post pass does to the finished scene; the defaults change nothing. */
struct PostSettings {
    float vignette{0.0F};                          // 0 no vignette, 1 corners black
    float saturation{1.0F};                        // 0 gray, 1 unchanged
    float contrast{1.0F};                          // 1 unchanged, pivots on mid gray
    math::Vec3 tint{math::Vec3(1.0F, 1.0F, 1.0F)}; // multiplied in last, linear rgb
    float outline{0.0F};                           // 0 no line, 1 full line
    float outlineStart{20.0F};                     // m from the eye, full line up to here
    float outlineEnd{45.0F};                       // m from the eye, no line from here on
};

/**
 * `a` at `t` 0, `b` at 1, every field blended evenly in between; exactly `a` and exactly `b` at
 * the two ends. `t` is not clamped.
 */
[[nodiscard]] constexpr PostSettings mix(const PostSettings& a, const PostSettings& b,
                                         float t) noexcept {
    // Weighted, not `a + (b - a) * t`: that form misses `b` by a rounding at t = 1.
    const float keep = 1.0F - t;
    const auto between = [keep, t](float from, float to) { return (from * keep) + (to * t); };
    return {
        .vignette = between(a.vignette, b.vignette),
        .saturation = between(a.saturation, b.saturation),
        .contrast = between(a.contrast, b.contrast),
        .tint = math::Vec3(between(a.tint.x, b.tint.x), between(a.tint.y, b.tint.y),
                           between(a.tint.z, b.tint.z)),
        .outline = between(a.outline, b.outline),
        .outlineStart = between(a.outlineStart, b.outlineStart),
        .outlineEnd = between(a.outlineEnd, b.outlineEnd),
    };
}

/** Fog start and end for an unfogged frame: farther than anything drawn, m. */
inline constexpr float kNoFog{1.0e9F};
/** Unit, world space, from the surface toward the light: normalized (0.4, 0.8, 0.45). */
inline constexpr math::Vec3 kDefaultLightDirection{math::Vec3(0.3995F, 0.7990F, 0.4494F)};

/**
 * What a frame looks like apart from its meshes: the sky, the fog, the light and the post pass.
 * The defaults are a black sky, no fog, the default sun and a post pass that changes nothing.
 */
struct Atmosphere {
    Sky sky{}; // drawn behind everything; its horizon is the fog color
    /** Linear fog from the eye: none up to the start, the horizon color from the end on. */
    float fogStart{kNoFog};                            // m
    float fogEnd{kNoFog};                              // m
    math::Vec3 lightDirection{kDefaultLightDirection}; // unit, world space, toward the light
    PostSettings post{};                               // the defaults change nothing
};

} // namespace engine
