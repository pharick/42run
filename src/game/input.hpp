#pragma once

namespace game {

/** The runner's controls, each an edge (went down this frame). */
struct PlayInput {
    bool left{false};
    bool right{false};
    bool jump{false};
    bool restart{false};
};

/** The orbit walk's controls: a slot step, and deltas from the mouse and the arrows. */
struct InspectInput {
    bool nextSlot{false};        // Enter: orbit the next slot ahead, wrapping
    bool toggleWireframe{false}; // Space: the collider boxes on or off
    float orbitYaw{0.0F};        // radians this frame; positive moves the eye to the right
    float orbitPitch{0.0F};      // radians this frame; positive looks down more
    float zoom{1.0F};            // factor this frame; under 1 closer
};

/** One frame of game input: the two mode sets and the toggles that work in either mode. */
struct Input {
    PlayInput play{};
    InspectInput inspect{};
    bool toggleInspect{false}; // F1
};

/**
 * `held` plus `fresh`: edges or-ed, orbit deltas added, zoom factors multiplied. Main keeps the
 * frames' input until a step consumes it.
 */
[[nodiscard]] inline Input mergeInput(const Input& held, const Input& fresh) noexcept {
    return Input{
        .play =
            {
                .left = held.play.left || fresh.play.left,
                .right = held.play.right || fresh.play.right,
                .jump = held.play.jump || fresh.play.jump,
                .restart = held.play.restart || fresh.play.restart,
            },
        .inspect =
            {
                .nextSlot = held.inspect.nextSlot || fresh.inspect.nextSlot,
                .toggleWireframe = held.inspect.toggleWireframe || fresh.inspect.toggleWireframe,
                .orbitYaw = held.inspect.orbitYaw + fresh.inspect.orbitYaw,
                .orbitPitch = held.inspect.orbitPitch + fresh.inspect.orbitPitch,
                .zoom = held.inspect.zoom * fresh.inspect.zoom,
            },
        .toggleInspect = held.toggleInspect || fresh.toggleInspect,
    };
}

} // namespace game
