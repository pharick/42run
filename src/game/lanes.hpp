#pragma once

#include <cstddef>

namespace game {

inline constexpr int kMinLane{-1};
inline constexpr int kMaxLane{1};
inline constexpr int kLaneCount{kMaxLane - kMinLane + 1}; // 3
inline constexpr float kLaneWidth{2.0F};                  // m between lane centres

/** World x of the centre of `lane`, m. */
[[nodiscard]] constexpr float laneX(int lane) noexcept {
    return static_cast<float>(lane) * kLaneWidth;
}

/** True for a lane on the track. */
[[nodiscard]] constexpr bool isLane(int lane) noexcept {
    return lane >= kMinLane && lane <= kMaxLane;
}

/** Row of `lane` in a per-lane array: `lane` - kMinLane. */
[[nodiscard]] constexpr std::size_t laneIndex(int lane) noexcept {
    return static_cast<std::size_t>(lane - kMinLane);
}

} // namespace game
