#pragma once

namespace engine {

/** Counters for one frame, reset by beginFrame and complete after endFrame. */
struct FrameStats {
    int submitted{};    // submitMesh calls
    int drawCalls{};    // glDrawElements calls, all three lists and the interface quads
    int blendedDraws{}; // of drawCalls, the glass pass
    int vaoBinds{};     // VAO switches; low when meshes sort well
    int wireframes{};   // submitWireframe calls
    int uiQuads{};      // submitUi calls
};

} // namespace engine
