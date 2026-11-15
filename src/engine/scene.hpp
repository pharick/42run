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

/** The sky's three colors, linear rgb; the horizon is also the fog color. */
struct Sky {
    math::Vec3 zenith;  // straight up
    math::Vec3 horizon; // at eye level
    math::Vec3 ground;  // below the horizon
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

} // namespace engine
