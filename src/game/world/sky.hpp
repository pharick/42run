#pragma once

#include "engine/render/scene.hpp"

namespace game {

/** How the day runs; the defaults are the shipped game. */
struct SkyTuning {
    float dayLength{240.0F}; // seconds for a full day; 0 stops the clock
    float startTime{0.35F};  // time of day a run starts at, 0 midnight to 1, 0.5 noon
};

/** The sky and the outside light at one time of day. */
struct SkyState {
    engine::Sky colors;
    float outside{1.0F}; // the world's light level, 0 to 1
};

/** The keyframes blended at `timeOfDay`, which wraps: 0 and 1 are both midnight. */
[[nodiscard]] SkyState skyAt(float timeOfDay) noexcept;

} // namespace game
