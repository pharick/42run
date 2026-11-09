#pragma once

#include "engine/camera.hpp"
#include "engine/mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/renderer.hpp"
#include "game/input.hpp"
#include "game/obstacles.hpp"
#include "game/track.hpp"

#include <cstddef>
#include <span>

namespace game {

/**
 * The orbit walk: pauses the run, orbits one slot of the ring and steps along it.
 * Needs a current GL context.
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
    /**
     * Submits the player box and every live obstacle box as wireframes, when on and active.
     * Never allocates.
     */
    void render(engine::Renderer& renderer, const Aabb& playerBox,
                const ObstacleField& obstacles) const;

    [[nodiscard]] bool active() const noexcept;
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
    engine::Mesh unitCubeMesh_{engine::unitCube()}; // for the wireframe boxes
};

} // namespace game
