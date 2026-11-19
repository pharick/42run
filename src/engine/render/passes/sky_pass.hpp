#pragma once

#include "engine/gpu/mesh.hpp"
#include "engine/gpu/shader.hpp"
#include "engine/gpu/texture.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/scene.hpp"

#include <filesystem>
#include <optional>

namespace engine {

/**
 * The sky: one full-screen triangle behind everything, with the skyline on its horizon. Owns
 * the sky shader and the skyline mask, a texture of three masks: red everything built, green
 * the near row, blue the lit windows (tools/skyline.py).
 */
class SkyPass {
public:
    /**
     * Loads the sky shader and images/skyline.bmp from `assetRoot`; prints the reason and
     * returns nullopt on failure. Needs a current GL context.
     */
    [[nodiscard]] static std::optional<SkyPass> create(const std::filesystem::path& assetRoot);

    /** Reloads the shader when one of its files changed. */
    void reloadIfChanged();
    /**
     * Draws `sky` over the whole bound framebuffer with `fullScreenTriangle`, the depth test
     * off for it, the skyline mask bound to kSkylineTextureUnit. Leaves the depth test on and
     * no VAO bound.
     */
    void draw(const FrameView& view, const Sky& sky, const Mesh& fullScreenTriangle);

private:
    explicit SkyPass(ShaderProgram shader, Texture skyline);

    ShaderProgram shader_;
    Texture skyline_; // the three masks of the skyline
};

} // namespace engine
