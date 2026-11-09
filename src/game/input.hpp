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

} // namespace game
