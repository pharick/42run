#pragma once

#include "engine/render/camera.hpp"
#include "game/play/input.hpp"
#include "game/world/track.hpp"

#include <cstddef>
#include <span>

namespace game {

/**
 * The orbit walk as state: whether it is on, the slot of the ring it orbits and steps along,
 * and whether the collider boxes show. It draws nothing: GameView submits the boxes.
 */
class Inspector {
public:
    static constexpr float kDistance{18.0F};    // m, a whole chunk in the frame
    static constexpr float kHeight{1.5F};       // m above the slot's floor
    static constexpr float kKeySpeed{1.5F};     // radians per second on the arrows
    static constexpr float kMouseSpeed{0.005F}; // radians per point of drag
    static constexpr float kZoomPerNotch{0.9F}; // wheel: factor per notch toward the target

    /** Enters on the slot that contains `playerZ`, or leaves; `chunks` is the ring. */
    void toggle(std::span<const PlacedChunk> chunks, float playerZ) noexcept;
    /** Leaves inspect mode. Called by the game on restart. */
    void leave() noexcept;
    /** Applies one frame of orbit input: the slot step wraps around the ring. Never allocates. */
    void update(const InspectInput& input, std::span<const PlacedChunk> chunks) noexcept;
    [[nodiscard]] bool active() const noexcept;
    /** True while the collider boxes are switched on; they show only while active() too. */
    [[nodiscard]] bool wireframes() const noexcept;
    /** The slot the orbit targets, an index into the ring; meaningful while active. */
    [[nodiscard]] std::size_t slot() const noexcept;
    /** The orbit's camera with `zFar`; meaningful while active. */
    [[nodiscard]] engine::Camera camera(float zFar) const noexcept;

private:
    /** Points the orbit at `chunk`: its z midpoint, floor plus kHeight. */
    void aimAt(const PlacedChunk& chunk) noexcept;

    bool active_{false};
    bool wireframes_{true}; // on by default: the walk is for the colliders
    std::size_t slot_{0};
    engine::OrbitCamera orbitCamera_;
};

} // namespace game
