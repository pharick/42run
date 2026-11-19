#include "engine/render/passes/sky_pass.hpp"

#include "engine/data/bmp.hpp"
#include "engine/data/image.hpp"
#include "engine/gl/gl.hpp"
#include "engine/render/passes/texture_units.hpp"

#include <utility>

namespace engine {

std::optional<SkyPass> SkyPass::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shader =
        ShaderProgram::load(assetRoot / "shaders/sky.vert", assetRoot / "shaders/sky.frag");
    if (!shader) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }
    const std::optional<Image> skyline = loadBmp(assetRoot / "images/skyline.bmp");
    if (!skyline) {
        return std::nullopt; // loadBmp printed the reason
    }
    // Linear: the mask is magnified on screen, and its soft edges should stay soft.
    return SkyPass{std::move(*shader), Texture(*skyline, TextureFilter::Linear)};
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
    skyline_.bind(kSkylineTextureUnit);
    shader_.setInt("uSkyline", kSkylineTextureUnit);
    shader_.setFloat("uSkylineLights", sky.skylineLights);

    // draw
    GL_CHECK(gl::BindVertexArray(fullScreenTriangle.vao()));
    GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));
    GL_CHECK(gl::BindVertexArray(0));

    // cleanup
    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
}

SkyPass::SkyPass(ShaderProgram shader, Texture skyline)
    : shader_{std::move(shader)}, skyline_{std::move(skyline)} {}

} // namespace engine
