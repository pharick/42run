#pragma once

namespace game {

/** One frame of game input, mapped from keys; each flag is an edge (went down this frame). */
struct Input {
    bool left{false};
    bool right{false};
    bool jump{false};
    bool restart{false};
    bool toggleDebug{false};
};

} // namespace game
