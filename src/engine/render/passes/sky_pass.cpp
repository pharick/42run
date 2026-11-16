#include "engine/render/passes/sky_pass.hpp"

#include "engine/gl/gl.hpp"

#include <utility>

namespace engine {

std::optional<SkyPass> SkyPass::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shader =
        ShaderProgram::load(assetRoot / "shaders/sky.vert", assetRoot / "shaders/sky.frag");
    if (!shader) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }
    return SkyPass{std::move(*shader)};
}

void SkyPass::reloadIfChanged() {
    shader_.reloadIfChanged();
}

void SkyPass::draw(const FrameView& view, const Sky& sky, const Mesh& fullScreenTriangle) {
    // set parameters
    GL_CHECK(gl::Disable(GL_DEPTH_TEST));

    // prepare shader
    shader_.use();
    shader_.setMat4("uInverseViewProjection",
                    math::inverse(view.viewProjection).value_or(math::Mat4::identity()));
    shader_.setVec3("uSkyZenith", sky.zenith);
    shader_.setVec3("uSkyHorizon", sky.horizon);
    shader_.setVec3("uSkyGround", sky.ground);

    // draw
    GL_CHECK(gl::BindVertexArray(fullScreenTriangle.vao()));
    GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));
    GL_CHECK(gl::BindVertexArray(0));

    // cleanup
    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
}

SkyPass::SkyPass(ShaderProgram shader) : shader_{std::move(shader)} {}

} // namespace engine
