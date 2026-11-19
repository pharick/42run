#pragma once

#include "game/play/player.hpp"
#include "game/world/aabb.hpp"
#include "game/world/lane_occupancy.hpp"

#include <cstdint>

namespace game {

/** How a hit of the player's box on an obstacle's ends. */
enum class HitKind : std::uint8_t {
    Crash,   // the run ends
    Stumble, // the run goes on, slower for a while
};

/**
 * The slow-down after a hit from above, and the rule that tells such a hit from a crash. A
 * player who comes down on a hop or a hurdle stumbles: it bounces off the top, and the run's
 * speed eases down to kSpeed of the difficulty curve's in kDrop seconds and back up to it in
 * kRecovery more.
 */
class Stumble {
public:
    static constexpr float kDepth{0.3F};    // m the box's bottom may be under the obstacle's top
    static constexpr float kSpeed{0.6F};    // of the curve's speed, at the slowest
    static constexpr float kDrop{0.12F};    // seconds from the hit to the slowest
    static constexpr float kRecovery{1.2F}; // seconds from the slowest back to the full speed
    static constexpr float kDuration{kDrop + kRecovery}; // seconds a stumble is active
    static constexpr float kBounce{0.5F}; // of the jump's takeoff speed: the kick up off the top

    /**
     * What the first contact of `playerBox` with the box `obstacle` of `kind` is. Stumble for an
     * airborne player whose box has its bottom at most kDepth under the obstacle's top, on a Hop
     * or a Hurdle, while no stumble is wearing off; else Crash. Sideways it does not look: a
     * clip in a lane change is judged by its height like any other hit.
     */
    [[nodiscard]] HitKind classify(const Aabb& playerBox, PlayerState state, const Aabb& obstacle,
                                   CellKind kind) const noexcept;
    /** Starts the slow-down, from the full speed. */
    void start() noexcept;
    /** Advances the slow-down by `deltaTime` seconds. */
    void update(float deltaTime) noexcept;
    /** No stumble: the factor is 1. */
    void reset() noexcept;
    /** True while the slow-down is wearing off. */
    [[nodiscard]] bool active() const noexcept;
    /**
     * What the curve's speed is multiplied by: 1 at start(), eased down to kSpeed over kDrop,
     * eased back up to 1 over kRecovery, and 1 when not active. No step in it anywhere.
     */
    [[nodiscard]] float speedFactor() const noexcept;

private:
    float age_{kDuration}; // seconds since start(); kDuration and more when not active
};

} // namespace game
