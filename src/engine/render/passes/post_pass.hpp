#pragma once

#include "engine/gpu/mesh.hpp"
#include "engine/gpu/render_target.hpp"
#include "engine/gpu/shader.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/scene.hpp"

#include <filesystem>
#include <optional>

namespace engine {

/** The post pass: the finished scene through the post shader. Owns that shader. */
class PostPass {
public:
    /**
     * Loads the post shader from `assetRoot`; prints the reason and returns nullopt on failure.
     * Needs a current GL context.
     */
    [[nodiscard]] static std::optional<PostPass> create(const std::filesystem::path& assetRoot);

    /** Reloads the shader when one of its files changed. */
    void reloadIfChanged();
    /**
     * Draws the color, depth and normals of `target` over the whole bound framebuffer, which
     * must not be `target` itself, with `fullScreenTriangle`. Leaves the depth test off and the
     * triangle's VAO bound.
     */
    void draw(const FrameView& view, const PostSettings& settings, const RenderTarget& target,
              const Mesh& fullScreenTriangle);

private:
    explicit PostPass(ShaderProgram shader);

    ShaderProgram shader_;
};

} // namespace engine
