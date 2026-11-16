#pragma once

#include "engine/gpu/mesh.hpp"
#include "engine/gpu/shader.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/scene.hpp"

#include <filesystem>
#include <optional>

namespace engine {

/** The sky: one full-screen triangle behind everything. Owns the sky shader. */
class SkyPass {
public:
    /**
     * Loads the sky shader from `assetRoot`; prints the reason and returns nullopt on failure.
     * Needs a current GL context.
     */
    [[nodiscard]] static std::optional<SkyPass> create(const std::filesystem::path& assetRoot);

    /** Reloads the shader when one of its files changed. */
    void reloadIfChanged();
    /**
     * Draws `sky` over the whole bound framebuffer with `fullScreenTriangle`, the depth test
     * off for it. Leaves the depth test on and no VAO bound.
     */
    void draw(const FrameView& view, const Sky& sky, const Mesh& fullScreenTriangle);

private:
    explicit SkyPass(ShaderProgram shader);

    ShaderProgram shader_;
};

} // namespace engine
