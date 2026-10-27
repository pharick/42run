#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"

namespace engine {

/* Camera */

/** A look-at camera: eye, target and up in world space (m) plus the perspective frustum. */
struct Camera {
    math::Vec3 position{math::Vec3(0.0F, 2.0F, 6.0F)}; // eye, m
    math::Vec3 target{math::Vec3(0.0F, 1.0F, 0.0F)};   // looked-at point, m
    math::Vec3 up{math::Vec3(0.0F, 1.0F, 0.0F)};
    float fovY{math::radians(50.0F)}; // vertical field of view, radians
    float zNear{0.1F};                // m
    float zFar{100.0F};               // m

    /** World-to-view matrix (lookAt). */
    [[nodiscard]] math::Mat4 view() const noexcept;
    /** Perspective projection for `aspect` = width / height. */
    [[nodiscard]] math::Mat4 projection(float aspect) const noexcept;
    /** projection(aspect) * view(). */
    [[nodiscard]] math::Mat4 viewProjection(float aspect) const noexcept;
};

/* OrbitCamera */

/**
 * An eye orbiting `target`: yaw around y, pitch above the horizon. Reserved for the M3.8 orbit
 * walk.
 */
struct OrbitCamera {
    math::Vec3 target{math::Vec3(0.0F, 0.4F, 0.0F)}; // m
    float distance{4.5F};                             // m
    float yaw{math::radians(30.0F)};                  // radians
    float pitch{math::radians(25.0F)};                // radians, kept within +-89 degrees
    float minDistance{0.5F};                          // m
    float maxDistance{50.0F};                         // m

    /** Adds the deltas (radians); pitch is clamped to +-89 degrees so `up` stays valid. */
    void rotate(float deltaYaw, float deltaPitch) noexcept;
    /** Multiplies the distance by `factor`, clamped to [minDistance, maxDistance]. */
    void zoom(float factor) noexcept;

    /** The eye position for the current yaw, pitch and distance. */
    [[nodiscard]] math::Vec3 position() const noexcept;
    /** The equivalent Camera, with the default frustum. */
    [[nodiscard]] Camera camera() const noexcept;
};

} // namespace engine
