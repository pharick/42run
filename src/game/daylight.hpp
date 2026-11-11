#pragma once

#include <algorithm>

namespace game {

/** How the outside light reaches a room; the defaults are the shipped game. */
struct LightTuning {
    float outside{1.0F}; // the world's light level, 0 night to 1 full day
    float floor{0.15F};  // the least a closed room gets
};

/** A room's daylight level: max(floor, outside * factor); `factor` is 0 to 1. */
[[nodiscard]] constexpr float daylightLevel(float factor, const LightTuning& tuning) noexcept {
    return std::max(tuning.floor, tuning.outside * factor);
}

} // namespace game
