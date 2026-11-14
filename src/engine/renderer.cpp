#include "engine/renderer.hpp"

#include "engine/bmp.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/transform.hpp"

#include <algorithm>
#include <utility>

namespace engine {

std::optional<Renderer> Renderer::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> objectsShaderProgram =
        ShaderProgram::load(assetRoot / "shaders/objects.vert", assetRoot / "shaders/objects.frag");
    if (!objectsShaderProgram) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    std::optional<ShaderProgram> skyShaderProgram =
        ShaderProgram::load(assetRoot / "shaders/sky.vert", assetRoot / "shaders/sky.frag");
    if (!skyShaderProgram) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    std::optional<ShaderProgram> postShaderProgram =
        ShaderProgram::load(assetRoot / "shaders/post.vert", assetRoot / "shaders/post.frag");
    if (!postShaderProgram) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    std::optional<ShaderProgram> uiShaderProgram =
        ShaderProgram::load(assetRoot / "shaders/ui.vert", assetRoot / "shaders/ui.frag");
    if (!uiShaderProgram) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    const std::optional<Image> paletteImage = loadBmp(assetRoot / "images/palette.bmp");
    if (!paletteImage) {
        return std::nullopt; // loadBmp printed the reason
    }
    Texture paletteTexture(*paletteImage);

    const std::optional<Image> emissiveLightMaskImage =
        loadBmp(assetRoot / "images/emissive_light_mask.bmp");
    if (!emissiveLightMaskImage) {
        return std::nullopt; // loadBmp printed the reason
    }
    Texture emissiveLightMask(*emissiveLightMaskImage);

    const std::optional<Image> uiFontMapImage = loadBmp(assetRoot / "fonts/ui.bmp");
    if (!uiFontMapImage) {
        return std::nullopt; // loadBmp printed the reason
    }
    Texture uiFontMap(*uiFontMapImage, TextureFilter::Linear);

    return Renderer{
        std::move(*objectsShaderProgram),
        std::move(*skyShaderProgram),
        std::move(*postShaderProgram),
        std::move(*uiShaderProgram),
        std::move(paletteTexture),
        std::move(emissiveLightMask),
        std::move(uiFontMap),
    };
}

void Renderer::beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera) {
    objectsShaderProgram_.reloadIfChanged();
    skyShaderProgram_.reloadIfChanged();
    postShaderProgram_.reloadIfChanged();
    uiShaderProgram_.reloadIfChanged();

    // make or remake the target
    if (!sceneTarget_ || sceneTarget_->width() != framebufferWidth ||
        sceneTarget_->height() != framebufferHeight) {
        sceneTarget_ = RenderTarget::create(framebufferWidth, framebufferHeight);
    }

    if (sceneTarget_) {
        sceneTarget_->bind();
    }

    GL_CHECK(gl::Viewport(0, 0, framebufferWidth, framebufferHeight));

    GL_CHECK(gl::ClearColor(sky_.horizon.x, sky_.horizon.y, sky_.horizon.z, 1.0F));
    GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    framebufferHeight_ = framebufferHeight;
    aspectRatio_ = framebufferHeight > 0 ? static_cast<float>(framebufferWidth) /
                                               static_cast<float>(framebufferHeight)
                                         : 1.0F;
    viewProjectionMatrix_ = camera.viewProjection(aspectRatio_);
    cameraPosition_ = camera.position;
    zNear_ = camera.zNear;
    zFar_ = camera.zFar;

    drawList_.clear();
    wireframeList_.clear();
    hudList_.clear();
    uiQuads_.clear();

    lastFrameStats_ = {};
}

void Renderer::submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix) {
    drawList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
    ++lastFrameStats_.submitted;
}

void Renderer::submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix) {
    wireframeList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
    ++lastFrameStats_.wireframes;
}

void Renderer::submitHud(const Mesh& mesh, const math::Mat4& modelMatrix) {
    hudList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
    ++lastFrameStats_.hudElements;
}

void Renderer::submitUi(const UiQuad& quad) {
    uiQuads_.push_back(quad);
    ++lastFrameStats_.uiQuads;
}

void Renderer::setBrightnessZones(std::span<const BrightnessZone> zones) noexcept {
    brightnessZoneCount_ = std::min(zones.size(), brightnessZones_.size());
    std::copy_n(zones.begin(), brightnessZoneCount_, brightnessZones_.begin());
}

void Renderer::setPointLights(std::span<const PointLight> lights) noexcept {
    pointLightCount_ = std::min(lights.size(), pointLights_.size());
    std::copy_n(lights.begin(), pointLightCount_, pointLights_.begin());
}

void Renderer::setFog(float start, float end) noexcept {
    fogStart_ = start;
    fogEnd_ = end;
}

void Renderer::setPost(const PostSettings& post) noexcept {
    postSettings_ = post;
}

void Renderer::renderSky() {
    // set parameters
    GL_CHECK(gl::Disable(GL_DEPTH_TEST));

    // prepare shader
    skyShaderProgram_.use();
    skyShaderProgram_.setMat4(
        "uInverseViewProjection",
        math::inverse(viewProjectionMatrix_).value_or(math::Mat4::identity()));
    skyShaderProgram_.setVec3("uSkyZenith", sky_.zenith);
    skyShaderProgram_.setVec3("uSkyHorizon", sky_.horizon);
    skyShaderProgram_.setVec3("uSkyGround", sky_.ground);

    // draw
    GL_CHECK(gl::BindVertexArray(fullScreenTriangleMesh_.vao()));
    GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));
    GL_CHECK(gl::BindVertexArray(0));

    // cleanup
    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
}

void Renderer::renderObjects() {
    // prepare shader
    objectsShaderProgram_.use();
    objectsShaderProgram_.setInt("uPalette", 0);
    objectsShaderProgram_.setInt("uEmissiveLightMask", 1);
    objectsShaderProgram_.setMat4("uViewProjectionMatrix", viewProjectionMatrix_);
    objectsShaderProgram_.setVec3("uLightDirection", lightDirection_);
    objectsShaderProgram_.setVec3("uCameraPosition", cameraPosition_);
    objectsShaderProgram_.setVec3("uFogColor", sky_.horizon);
    objectsShaderProgram_.setFloat("uFogStart", fogStart_);
    objectsShaderProgram_.setFloat("uFogEnd", fogEnd_);

    std::array<math::Vec3, kMaxBrightnessZones> brightnessZones{};
    for (std::size_t i = 0; i < brightnessZoneCount_; ++i) {
        brightnessZones[i] = math::Vec3(brightnessZones_[i].zStart, brightnessZones_[i].zEnd,
                                        brightnessZones_[i].value);
    }
    objectsShaderProgram_.setVec3Array("uBrightnessZones",
                                       {brightnessZones.data(), brightnessZoneCount_});
    objectsShaderProgram_.setInt("uBrightnessZoneCount", static_cast<int>(brightnessZoneCount_));

    std::array<math::Vec4, kMaxPointLights> pointLightPositions{};
    std::array<math::Vec3, kMaxPointLights> pointLightColors{};
    for (std::size_t i = 0; i < pointLightCount_; ++i) {
        const PointLight& light = pointLights_[i];
        pointLightPositions[i] =
            math::Vec4(light.position.x, light.position.y, light.position.z, light.radius);
        pointLightColors[i] = light.color;
    }
    objectsShaderProgram_.setVec4Array("uPointLightPositions",
                                       {pointLightPositions.data(), pointLightCount_});
    objectsShaderProgram_.setVec3Array("uPointLightColors",
                                       {pointLightColors.data(), pointLightCount_});
    objectsShaderProgram_.setInt("uPointLightCount", static_cast<int>(pointLightCount_));

    paletteTexture_.bind(0);
    emissiveLightMask_.bind(1);

    std::ranges::sort(drawList_, {}, [](const DrawItem& item) { return item.mesh->vao(); });

    GLuint boundVao{0};
    drawList(drawList_, IndexRange::Opaque, boundVao);

    GL_CHECK(gl::Enable(GL_BLEND));
    GL_CHECK(gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
    GL_CHECK(gl::DepthMask(GL_FALSE));
    drawList(drawList_, IndexRange::Blended, boundVao);
    GL_CHECK(gl::Disable(GL_BLEND));
    GL_CHECK(gl::DepthMask(GL_TRUE));
}

void Renderer::renderPostProcessing(const RenderTarget& target) {
    RenderTarget::bindDefault();
    GL_CHECK(gl::Disable(GL_DEPTH_TEST));
    postShaderProgram_.use();
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE2));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, target.colorTexture()));
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE3));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, target.depthTexture()));
    postShaderProgram_.setInt("uScene", 2);
    postShaderProgram_.setInt("uDepth", 3);
    postShaderProgram_.setFloat("uVignette", postSettings_.vignette);
    postShaderProgram_.setFloat("uSaturation", postSettings_.saturation);
    postShaderProgram_.setFloat("uContrast", postSettings_.contrast);
    postShaderProgram_.setVec3("uTint", postSettings_.tint);
    postShaderProgram_.setFloat("uNear", zNear_);
    postShaderProgram_.setFloat("uFar", zFar_);
    postShaderProgram_.setFloat("uOutlineStart", postSettings_.outlineStart);
    postShaderProgram_.setFloat("uOutlineEnd", postSettings_.outlineEnd);
    postShaderProgram_.setFloat("uOutlineStrength", postSettings_.outline);
    GL_CHECK(gl::BindVertexArray(fullScreenTriangleMesh_.vao()));
    GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));
}

void Renderer::renderWireframes() {
    objectsShaderProgram_.use();
    objectsShaderProgram_.setInt("uBrightnessZoneCount", 0);
    objectsShaderProgram_.setInt("uPointLightCount", 0);
    objectsShaderProgram_.setFloat("uFogStart", kNoFog);
    objectsShaderProgram_.setFloat("uFogEnd", kNoFog);
    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_LINE));
    GL_CHECK(gl::Disable(GL_CULL_FACE));

    GLuint boundVao{0};
    drawList(wireframeList_, IndexRange::All, boundVao);

    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_FILL));
    GL_CHECK(gl::Enable(GL_CULL_FACE));
}

void Renderer::renderUi() {
    GL_CHECK(gl::Enable(GL_BLEND));
    GL_CHECK(gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));

    uiShaderProgram_.use();
    uiShaderProgram_.setMat4("uProjectionMatrix",
                             math::orthographic(0.0F, hudWidth(), 0.0F, kHudHeight, -1.0F, 1.0F));
    uiShaderProgram_.setFloat("uPixel", kHudHeight / static_cast<float>(framebufferHeight_));
    uiShaderProgram_.setFloat("uSpread", kUiAtlasSpread);

    uiFontMap_.bind(4);
    uiShaderProgram_.setInt("uFontMap", 4);

    GL_CHECK(gl::BindVertexArray(unitQuadMesh_.vao()));

    for (const UiQuad& quad : uiQuads_) {
        uiShaderProgram_.setVec4(
            "uRect", math::Vec4(quad.origin.x, quad.origin.y, quad.size.x, quad.size.y));
        uiShaderProgram_.setVec4("uFillLeft", quad.fill);
        uiShaderProgram_.setVec4("uFillRight", quad.fillRight);
        uiShaderProgram_.setVec4("uBorder", quad.border);
        uiShaderProgram_.setVec4("uCut", quad.cut);
        uiShaderProgram_.setFloat("uBorderWidth", quad.borderWidth);
        uiShaderProgram_.setFloat("uRadius", quad.radius);
        uiShaderProgram_.setInt("uSource", static_cast<int>(quad.source));
        uiShaderProgram_.setVec4("uCell", quad.cell);
        uiShaderProgram_.setFloat("uWeight", quad.weight);
        GL_CHECK(
            gl::DrawElements(GL_TRIANGLES, unitQuadMesh_.indexCount(), GL_UNSIGNED_INT, nullptr));
        ++lastFrameStats_.drawCalls;
    }

    GL_CHECK(gl::Disable(GL_BLEND));
    GL_CHECK(gl::BindVertexArray(0));
}

void Renderer::renderHud() {
    objectsShaderProgram_.use();
    objectsShaderProgram_.setMat4(
        "uViewProjectionMatrix",
        math::orthographic(0.0F, hudWidth(), 0.0F, kHudHeight, -1.0F, 1.0F));

    GLuint boundVao{0};
    drawList(hudList_, IndexRange::All, boundVao);

    GL_CHECK(gl::BindVertexArray(0));
    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::DepthMask(GL_TRUE));
}

FrameStats Renderer::endFrame() {
    if (!sceneTarget_) {
        return lastFrameStats_;
    }
    const RenderTarget& target = *sceneTarget_;
    target.bind();

    renderSky();
    renderObjects();
    renderPostProcessing(target);
    renderWireframes();
    renderUi();
    renderHud();

    return lastFrameStats_;
}

const FrameStats& Renderer::lastFrameStats() const noexcept {
    return lastFrameStats_;
}

float Renderer::hudWidth() const noexcept {
    return kHudHeight * aspectRatio_;
}

void Renderer::setSky(const Sky& sky) noexcept {
    sky_ = sky;
}

void Renderer::setLightDirection(math::Vec3 direction) noexcept {
    lightDirection_ = direction;
}

Renderer::Renderer(ShaderProgram objectsShaderProgram, ShaderProgram skyShaderProgram,
                   ShaderProgram postShaderProgram, ShaderProgram uiShaderProgram,
                   Texture paletteTexture, Texture emissiveLightMask, Texture uiFontMap)
    : objectsShaderProgram_{std::move(objectsShaderProgram)},
      skyShaderProgram_{std::move(skyShaderProgram)},
      postShaderProgram_{std::move(postShaderProgram)},
      uiShaderProgram_{std::move(uiShaderProgram)}, paletteTexture_{std::move(paletteTexture)},
      emissiveLightMask_{std::move(emissiveLightMask)}, uiFontMap_{std::move(uiFontMap)} {
    drawList_.reserve(kDefaultDrawListCapacity);
    wireframeList_.reserve(kDefaultDrawListCapacity);
    hudList_.reserve(kDefaultDrawListCapacity);
    uiQuads_.reserve(kDefaultDrawListCapacity);
}

void Renderer::drawList(std::span<const DrawItem> items, IndexRange range, GLuint& boundVao) {
    for (const DrawItem& item : items) {
        GLsizei indexOffset{0};
        GLsizei indexCount{0};

        switch (range) {
        case IndexRange::All:
            indexCount = item.mesh->indexCount();
            break;
        case IndexRange::Opaque:
            indexCount = item.mesh->opaqueIndexCount();
            break;
        case IndexRange::Blended:
            indexCount = item.mesh->blendedIndexCount();
            indexOffset = item.mesh->opaqueIndexCount();
            break;
        }
        if (indexCount == 0) {
            continue;
        }

        if (item.mesh->vao() != boundVao) {
            boundVao = item.mesh->vao();
            GL_CHECK(gl::BindVertexArray(boundVao));
            ++lastFrameStats_.vaoBinds;
        }

        const math::Mat4 normalMatrix = math::normalMatrix(item.modelMatrix);
        objectsShaderProgram_.setMat4("uModelMatrix", item.modelMatrix);
        objectsShaderProgram_.setMat4("uNormalMatrix", normalMatrix);

        GL_CHECK(gl::DrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT,
                                  reinterpret_cast<void*>(static_cast<std::uintptr_t>(
                                      indexOffset * sizeof(std::uint32_t)))));
        ++lastFrameStats_.drawCalls;
        if (range == IndexRange::Blended) {
            ++lastFrameStats_.blendedDraws;
        }
    }
}

} // namespace engine
