#include "engine/render/passes/object_pass.hpp"

#include "engine/data/bmp.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/transform.hpp"
#include "engine/render/passes/texture_units.hpp"

#include <algorithm>
#include <utility>

namespace engine {

std::optional<ObjectPass> ObjectPass::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shader =
        ShaderProgram::load(assetRoot / "shaders/objects.vert", assetRoot / "shaders/objects.frag");
    if (!shader) {
        return std::nullopt; // ShaderProgram::load printed the reason
    }

    const std::optional<Image> paletteImage = loadBmp(assetRoot / "images/palette.bmp");
    if (!paletteImage) {
        return std::nullopt; // loadBmp printed the reason
    }

    const std::optional<Image> emissiveLightMaskImage =
        loadBmp(assetRoot / "images/emissive_light_mask.bmp");
    if (!emissiveLightMaskImage) {
        return std::nullopt; // loadBmp printed the reason
    }

    return ObjectPass{std::move(*shader), Texture(*paletteImage), Texture(*emissiveLightMaskImage)};
}

void ObjectPass::reloadIfChanged() {
    shader_.reloadIfChanged();
}

void ObjectPass::clear() noexcept {
    litList_.clear();
    wireframeList_.clear();
}

void ObjectPass::submit(const Mesh& mesh, const math::Mat4& modelMatrix) {
    litList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
}

void ObjectPass::submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix) {
    wireframeList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
}

void ObjectPass::setBrightnessZones(std::span<const BrightnessZone> zones) noexcept {
    brightnessZoneCount_ = std::min(zones.size(), brightnessZones_.size());
    std::copy_n(zones.begin(), brightnessZoneCount_, brightnessZones_.begin());
}

void ObjectPass::setPointLights(std::span<const PointLight> lights) noexcept {
    pointLightCount_ = std::min(lights.size(), pointLights_.size());
    std::copy_n(lights.begin(), pointLightCount_, pointLights_.begin());
}

void ObjectPass::draw(const FrameView& view, const Atmosphere& atmosphere, FrameStats& stats) {
    // prepare shader
    shader_.use();
    shader_.setInt("uPalette", kPaletteTextureUnit);
    shader_.setInt("uEmissiveLightMask", kEmissiveLightMaskTextureUnit);
    shader_.setMat4("uViewProjectionMatrix", view.viewProjection);
    shader_.setVec3("uLightDirection", atmosphere.lightDirection);
    shader_.setVec3("uCameraPosition", view.eye);
    shader_.setVec3("uFogColor", atmosphere.sky.horizon);
    shader_.setFloat("uFogStart", atmosphere.fogStart);
    shader_.setFloat("uFogEnd", atmosphere.fogEnd);

    std::array<math::Vec3, kMaxBrightnessZones> brightnessZones{};
    for (std::size_t i = 0; i < brightnessZoneCount_; ++i) {
        brightnessZones[i] = math::Vec3(brightnessZones_[i].zStart, brightnessZones_[i].zEnd,
                                        brightnessZones_[i].value);
    }
    shader_.setVec3Array("uBrightnessZones", {brightnessZones.data(), brightnessZoneCount_});
    shader_.setInt("uBrightnessZoneCount", static_cast<int>(brightnessZoneCount_));

    std::array<math::Vec4, kMaxPointLights> pointLightPositions{};
    std::array<math::Vec3, kMaxPointLights> pointLightColors{};
    for (std::size_t i = 0; i < pointLightCount_; ++i) {
        const PointLight& light = pointLights_[i];
        pointLightPositions[i] =
            math::Vec4(light.position.x, light.position.y, light.position.z, light.radius);
        pointLightColors[i] = light.color;
    }
    shader_.setVec4Array("uPointLightPositions", {pointLightPositions.data(), pointLightCount_});
    shader_.setVec3Array("uPointLightColors", {pointLightColors.data(), pointLightCount_});
    shader_.setInt("uPointLightCount", static_cast<int>(pointLightCount_));

    palette_.bind(kPaletteTextureUnit);
    emissiveLightMask_.bind(kEmissiveLightMaskTextureUnit);

    std::ranges::sort(litList_, {}, [](const DrawItem& item) { return item.mesh->vao(); });

    GLuint boundVao{0};
    drawList(litList_, IndexRange::Opaque, boundVao, stats);

    GL_CHECK(gl::Enable(GL_BLEND));
    GL_CHECK(gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
    GL_CHECK(gl::DepthMask(GL_FALSE));
    drawList(litList_, IndexRange::Blended, boundVao, stats);
    GL_CHECK(gl::Disable(GL_BLEND));
    GL_CHECK(gl::DepthMask(GL_TRUE));
}

void ObjectPass::drawWireframes(FrameStats& stats) {
    shader_.use();
    shader_.setInt("uBrightnessZoneCount", 0);
    shader_.setInt("uPointLightCount", 0);
    shader_.setFloat("uFogStart", kNoFog);
    shader_.setFloat("uFogEnd", kNoFog);
    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_LINE));
    GL_CHECK(gl::Disable(GL_CULL_FACE));

    GLuint boundVao{0};
    drawList(wireframeList_, IndexRange::All, boundVao, stats);

    GL_CHECK(gl::PolygonMode(GL_FRONT_AND_BACK, GL_FILL));
    GL_CHECK(gl::Enable(GL_CULL_FACE));
}

ObjectPass::ObjectPass(ShaderProgram shader, Texture palette, Texture emissiveLightMask)
    : shader_{std::move(shader)}, palette_{std::move(palette)},
      emissiveLightMask_{std::move(emissiveLightMask)} {
    litList_.reserve(kListCapacity);
    wireframeList_.reserve(kListCapacity);
}

void ObjectPass::drawList(std::span<const DrawItem> items, IndexRange range, GLuint& boundVao,
                          FrameStats& stats) {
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
            ++stats.vaoBinds;
        }

        const math::Mat4 normalMatrix = math::normalMatrix(item.modelMatrix);
        shader_.setMat4("uModelMatrix", item.modelMatrix);
        shader_.setMat4("uNormalMatrix", normalMatrix);

        GL_CHECK(gl::DrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT,
                                  reinterpret_cast<void*>(static_cast<std::uintptr_t>(
                                      indexOffset * sizeof(std::uint32_t)))));
        ++stats.drawCalls;
        if (range == IndexRange::Blended) {
            ++stats.blendedDraws;
        }
    }
}

} // namespace engine
