#pragma once

#include <algorithm>

namespace game {

/** The difficulty curve: speed and the obstacle-free pick share, linear ramps over distance. */
struct Difficulty {
    float baseSpeed{8.0F};      // m/s at the start
    float maxSpeed{16.0F};      // m/s cap
    float rampDistance{600.0F}; // meters from baseSpeed to maxSpeed
    float easyShareStart{0.5F}; // probability of an obstacle-free pick at distance 0
    float easyShareEnd{0.0F};   // ... at rampDistance and beyond

    /** Where `distance` (m) sits on the ramp, 0 to 1. */
    [[nodiscard]] constexpr float progressAt(float distance) const noexcept {
        return std::clamp(distance / rampDistance, 0.0F, 1.0F);
    }

    /** Run speed at `distance`, m/s. */
    [[nodiscard]] constexpr float speedAt(float distance) const noexcept {
        return baseSpeed + ((maxSpeed - baseSpeed) * progressAt(distance));
    }

    /** Probability of an obstacle-free pick at `distance`, 0 to 1. */
    [[nodiscard]] constexpr float easyShareAt(float distance) const noexcept {
        return easyShareStart + ((easyShareEnd - easyShareStart) * progressAt(distance));
    }
};

} // namespace game
