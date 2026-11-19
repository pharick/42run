#include "engine/render/passes/ui_pass.hpp"

#include "engine/data/bmp.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/transform.hpp"
#include "engine/render/passes/texture_units.hpp"

#include <utility>

namespace engine {

std::optional<UiPass> UiPass::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shader =
        ShaderProgram::load(assetRoot / "shaders/ui.vert", assetRoot / "shaders/ui.frag");
    if (!shader) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    const std::optional<Image> fontMapImage = loadBmp(assetRoot / "fonts/ui.bmp");
    if (!fontMapImage) {
        return std::nullopt; // loadBmp printed the reason
    }

    const std::optional<Image> pictureMapImage = loadBmp(assetRoot / "images/portraits.bmp");
    if (!pictureMapImage) {
        return std::nullopt; // loadBmp printed the reason
    }

    return UiPass{std::move(*shader), Texture(*fontMapImage, TextureFilter::Linear),
                  Texture(*pictureMapImage, TextureFilter::Linear)};
}

void UiPass::reloadIfChanged() {
    shader_.reloadIfChanged();
}

void UiPass::clear() noexcept {
    quads_.clear();
}

void UiPass::submit(const UiQuad& quad) {
    quads_.push_back(quad);
}

void UiPass::draw(const FrameView& view, FrameStats& stats) {
    GL_CHECK(gl::Enable(GL_BLEND));
    GL_CHECK(gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));

    shader_.use();
    shader_.setMat4("uProjectionMatrix", math::orthographic(0.0F, kCanvasHeight * view.aspect, 0.0F,
                                                            kCanvasHeight, -1.0F, 1.0F));
    shader_.setFloat("uPixel", kCanvasHeight / static_cast<float>(view.framebufferHeight));
    shader_.setFloat("uSpread", kUiAtlasSpread);

    fontMap_.bind(kUiFontMapTextureUnit);
    shader_.setInt("uFontMap", kUiFontMapTextureUnit);
    pictureMap_.bind(kUiPictureMapTextureUnit);
    shader_.setInt("uPictureMap", kUiPictureMapTextureUnit);

    GL_CHECK(gl::BindVertexArray(unitQuad_.vao()));

    for (const UiQuad& quad : quads_) {
        shader_.setVec4("uRect",
                        math::Vec4(quad.origin.x, quad.origin.y, quad.size.x, quad.size.y));
        shader_.setVec4("uFillLeft", quad.fill);
        shader_.setVec4("uFillRight", quad.fillRight);
        shader_.setVec4("uBorder", quad.border);
        shader_.setVec4("uCut", quad.cut);
        shader_.setFloat("uBorderWidth", quad.borderWidth);
        shader_.setFloat("uRadius", quad.radius);
        shader_.setInt("uSource", static_cast<int>(quad.source));
        shader_.setVec4("uCell", quad.cell);
        shader_.setFloat("uWeight", quad.weight);
        GL_CHECK(gl::DrawElements(GL_TRIANGLES, unitQuad_.indexCount(), GL_UNSIGNED_INT, nullptr));
        ++stats.drawCalls;
    }

    GL_CHECK(gl::Disable(GL_BLEND));
    GL_CHECK(gl::BindVertexArray(0));
}

UiPass::UiPass(ShaderProgram shader, Texture fontMap, Texture pictureMap)
    : shader_{std::move(shader)}, fontMap_{std::move(fontMap)}, pictureMap_{std::move(pictureMap)} {
    quads_.reserve(kListCapacity);
}

} // namespace engine
