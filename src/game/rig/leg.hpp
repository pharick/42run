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

/** Where a foot is against its hip at one moment of a stride. */
struct StridePoint {
    float forward{0.0F}; // m ahead of the hip
    float arc{0.0F};     // 0 on the ground, 1 at the middle of the swing
};

/**
 * A foot's path through one stride. `u` is its place in the cycle in [0, 1), 0 as it lands;
 * a cycle covers `strideLength` m of ground and the foot is planted for `contactLength` m of
 * it. Planted, it moves back against the hip at the ground's speed. In the swing a cubic takes
 * it from behind to ahead, leaving the ground and meeting it again at that speed: the foot
 * goes on trailing after it lifts, and reaches past its landing point before it comes down.
 * Never allocates.
 */
[[nodiscard]] StridePoint strideAt(float u, float strideLength, float contactLength) noexcept;

} // namespace game
