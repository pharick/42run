#include "engine/render/passes/post_pass.hpp"

#include "engine/gl/gl.hpp"
#include "engine/render/passes/texture_units.hpp"

#include <utility>

namespace engine {

std::optional<PostPass> PostPass::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shader =
        ShaderProgram::load(assetRoot / "shaders/post.vert", assetRoot / "shaders/post.frag");
    if (!shader) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }
    return PostPass{std::move(*shader)};
}

void PostPass::reloadIfChanged() {
    shader_.reloadIfChanged();
}

void PostPass::draw(const FrameView& view, const PostSettings& settings, const RenderTarget& target,
                    const Mesh& fullScreenTriangle) {
    GL_CHECK(gl::Disable(GL_DEPTH_TEST));
    shader_.use();
    target.bindColorTexture(kSceneColorTextureUnit);
    target.bindDepthTexture(kSceneDepthTextureUnit);
    target.bindNormalTexture(kSceneNormalTextureUnit);
    shader_.setInt("uScene", kSceneColorTextureUnit);
    shader_.setInt("uDepth", kSceneDepthTextureUnit);
    shader_.setInt("uNormal", kSceneNormalTextureUnit);
    shader_.setFloat("uVignette", settings.vignette);
    shader_.setFloat("uSaturation", settings.saturation);
    shader_.setFloat("uContrast", settings.contrast);
    shader_.setVec3("uTint", settings.tint);
    shader_.setFloat("uNear", view.zNear);
    shader_.setFloat("uFar", view.zFar);
    shader_.setFloat("uOutlineStart", settings.outlineStart);
    shader_.setFloat("uOutlineEnd", settings.outlineEnd);
    shader_.setFloat("uOutlineStrength", settings.outline);
    GL_CHECK(gl::BindVertexArray(fullScreenTriangle.vao()));
    GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));
}

PostPass::PostPass(ShaderProgram shader) : shader_{std::move(shader)} {}

} // namespace engine
