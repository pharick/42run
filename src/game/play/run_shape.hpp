#pragma once

namespace game {

/**
 * How the player moves on a stretch, at the difficulty curve's speed: what the obstacles are
 * spaced for and the coins laid along. The defaults are the shipped game at its base speed.
 */
struct RunShape {
    float speed{8.0F};        // m/s along the track
    float jumpHeight{1.25F};  // m at the apex
    float jumpDuration{0.6F}; // seconds from takeoff to landing
    float laneEase{10.0F};    // 1/s, the rate of the lane change
};

} // namespace game
