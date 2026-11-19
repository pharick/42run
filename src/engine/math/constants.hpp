#pragma once

#include <numbers>

namespace math {

inline constexpr float kPi{std::numbers::pi_v<float>};
inline constexpr float kTau{2.0F * kPi}; // radians in a full turn
inline constexpr float kEpsilon{1e-6F};  // magnitudes below this count as zero

} // namespace math
