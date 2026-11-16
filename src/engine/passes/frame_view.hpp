#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

namespace engine {

/** What every pass reads about the frame: the camera and the window of the last beginFrame. */
struct FrameView {
    math::Mat4 viewProjection{math::Mat4::identity()};
    math::Vec3 eye;           // m, world space
    float zNear{0.1F};        // m
    float zFar{100.0F};       // m
    float aspect{1.0F};       // framebuffer width over height
    int framebufferHeight{0}; // pixels
};

} // namespace engine
