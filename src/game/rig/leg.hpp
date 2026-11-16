#pragma once

namespace game {

/**
 * A leg's two angles, radians from straight down: the thigh positive back, the knee positive bent.
 */
struct LegAngles {
    float thigh{0.0F}; // from straight down
    float knee{0.0F};  // 0 straight
};

/**
 * Two-bone inverse kinematics in the leg's plane: the angles that put the ankle `forward` m ahead
 * of the hip and `down` m below it. A point out of reach is pulled in along its line, so the leg
 * is straight. Never allocates.
 */
[[nodiscard]] LegAngles solveLeg(float thighLength, float shinLength, float forward,
                                 float down) noexcept;

} // namespace game
