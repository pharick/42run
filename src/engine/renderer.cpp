#include "engine/renderer.hpp"

#include "engine/bmp.hpp"
#include "engine/gl/gl.hpp"

#include <algorithm>
#include <utility>

namespace engine {

std::optional<Renderer> Renderer::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shaderProgram =
        ShaderProgram::load(assetRoot / "shaders/mesh.vert", assetRoot / "shaders/mesh.frag");
    if (!shaderProgram) {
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

    return Renderer{std::move(*shaderProgram), std::move(paletteTexture),
                    std::move(emissiveLightMask)};
}

void Renderer::beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera) {
    shaderProgram_.reloadIfChanged();

    GL_CHECK(gl::Viewport(0, 0, framebufferWidth, framebufferHeight));

    GL_CHECK(gl::ClearColor(clearColor_.x, clearColor_.y, clearColor_.z, 1.0F));
    GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    aspectRatio_ = framebufferHeight > 0 ? static_cast<float>(framebufferWidth) /
                                               static_cast<float>(framebufferHeight)
                                         : 1.0F;
    viewProjectionMatrix_ = camera.viewProjection(aspectRatio_);
    cameraPosition_ = camera.position;

    drawList_.clear();
    wireframeList_.clear();
    hudList_.clear();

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

FrameStats Renderer::endFrame() {
    shaderProgram_.use();
    shaderProgram_.setInt("uPalette", 0);
    shaderProgram_.setInt("uEmissiveLightMask", 1);
    shaderProgram_.setMat4("uViewProjectionMatrix", viewProjectionMatrix_);
    shaderProgram_.setVec3("uLightDirection", light_.direction);
    shaderProgram_.setVec3("uCameraPosition", cameraPosition_);
    shaderProgram_.setVec3("uFogColor", clearColor_);
    shaderProgram_.setFloat("uFogStart", fogStart_);
    shaderProgram_.setFloat("uFogEnd", fogEnd_);

    std::array<math::Vec3, kMaxBrightnessZones> brightnessZones{};
    for (std::size_t i = 0; i < brightnessZoneCount_; ++i) {
        brightnessZones[i] = math::Vec3(brightnessZones_[i].zStart, brightnessZones_[i].zEnd,
                                        brightnessZones_[i].value);
    }
    shaderProgram_.setVec3Array("uBrightnessZones", {brightnessZones.data(), brightnessZoneCount_});
    shaderProgram_.setInt("uBrightnessZoneCount", static_cast<int>(brightnessZoneCount_));

    std::array<math::Vec4, kMaxPointLights> pointLightPositions{};
    std::array<math::Vec3, kMaxPointLights> pointLightColors{};
    for (std::size_t i = 0; i < pointLightCount_; ++i) {
        const PointLight& light = pointLights_[i];
        pointLightPositions[i] =
            math::Vec4(light.position.x, light.position.y, light.position.z, light.radius);
        pointLightColors[i] = light.color;
    }
    shaderProgram_.setVec4Array("uPointLightPositions",
                                {pointLightPositions.data(), pointLightCount_});
    shaderProgram_.setVec3Array("uPointLightColors", {pointLightColors.data(), pointLightCount_});
    shaderProgram_.setInt("uPointLightCount", static_cast<int>(pointLightCount_));

    paletteTexture_.bind(0);
    emissiveLightMask_.bind(1);

    std::ranges::sort(drawList_, {}, [](const DrawItem& item) { return item.mesh->vao(); });

    GLuint boundVao{0};
    drawList(drawList_, boundVao);

    // Wireframe meshes are drawn with no depth test, no culling and no brightness zones,
    // lighting or fog, so they are always visible on top of the scene.
    shaderProgram_.setInt("uBrightnessZoneCount", 0);
    shaderProgram_.setInt("uPointLightCount", 0);
    shaderProgram_.setFloat("uFogStart", kNoFog);
    shaderProgram_.setFloat("uFogEnd", kNoFog);
    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_LINE));
    GL_CHECK(gl::Disable(GL_CULL_FACE));
    GL_CHECK(gl::Disable(GL_DEPTH_TEST));

    drawList(wireframeList_, boundVao);

    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_FILL));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    shaderProgram_.setMat4("uViewProjectionMatrix",
                           math::orthographic(0.0F, hudWidth(), 0.0F, kHudHeight, -1.0F, 1.0F));

    drawList(hudList_, boundVao);

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::BindVertexArray(0));

    return lastFrameStats_;
}

const FrameStats& Renderer::lastFrameStats() const noexcept {
    return lastFrameStats_;
}

float Renderer::hudWidth() const noexcept {
    return kHudHeight * aspectRatio_;
}

void Renderer::setClearColor(const math::Vec3& color) noexcept {
    clearColor_ = color;
}

void Renderer::setLight(const DirectionalLight& light) noexcept {
    light_ = light;
}

Renderer::Renderer(ShaderProgram shaderProgram, Texture paletteTexture, Texture emissiveLightMask)
    : shaderProgram_{std::move(shaderProgram)}, paletteTexture_{std::move(paletteTexture)},
      emissiveLightMask_{std::move(emissiveLightMask)} {
    drawList_.reserve(kDefaultDrawListCapacity);
    wireframeList_.reserve(kDefaultDrawListCapacity);
    hudList_.reserve(kDefaultDrawListCapacity);
}

void Renderer::drawList(std::span<const DrawItem> items, GLuint& boundVao) {
    for (const DrawItem& item : items) {
        if (item.mesh->vao() != boundVao) {
            boundVao = item.mesh->vao();
            GL_CHECK(gl::BindVertexArray(boundVao));
            ++lastFrameStats_.vaoBinds;
        }

        const math::Mat4 normalMatrix = math::normalMatrix(item.modelMatrix);
        shaderProgram_.setMat4("uModelMatrix", item.modelMatrix);
        shaderProgram_.setMat4("uNormalMatrix", normalMatrix);

        GL_CHECK(gl::DrawElements(GL_TRIANGLES, item.mesh->indexCount(), GL_UNSIGNED_INT, nullptr));
        ++lastFrameStats_.drawCalls;
    }
}

} // namespace engine
