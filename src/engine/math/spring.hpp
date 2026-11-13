#pragma once

#include <cmath>
#include <numbers>

namespace math {

/**
 * A value pulled toward a target by a critically damped spring: the fastest pull that never
 * swings past a target at rest. Each step is the exact solution of the spring's equation, so
 * the motion is the same whatever the frame rate.
 */
struct Spring {
    float value{0.0F};
    float velocity{0.0F}; // per second

    /**
     * Advances `deltaTime` seconds toward `target`. `rate`, 1/s, is the stiffness: from rest the
     * value is within 2 % of a still target after about 6 / rate seconds. Never allocates.
     */
    void update(float target, float rate, float deltaTime) noexcept {
        const float offset = value - target;
        const float pull = (velocity + (rate * offset)) * deltaTime;
        const float decay = std::exp(-rate * deltaTime);
        value = target + ((offset + pull) * decay);
        velocity = (velocity - (rate * pull)) * decay;
    }

    /**
     * A push away from the target. From rest it carries the value `peak` off, 1 / rate seconds
     * later, before the spring brings it back.
     */
    void kick(float peak, float rate) noexcept {
        velocity += peak * rate * std::numbers::e_v<float>;
    }
};

} // namespace math
