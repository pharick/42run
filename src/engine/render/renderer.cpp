#include "engine/render/renderer.hpp"

#include "engine/gl/gl.hpp"

#include <utility>

namespace engine {

std::optional<Renderer> Renderer::create(const std::filesystem::path& assetRoot) {
    std::optional<ObjectPass> objects = ObjectPass::create(assetRoot);
    if (!objects) {
        return std::nullopt; // ObjectPass::create printed the reason
    }

    std::optional<SkyPass> sky = SkyPass::create(assetRoot);
    if (!sky) {
        return std::nullopt; // SkyPass::create printed the reason
    }

    std::optional<PostPass> post = PostPass::create(assetRoot);
    if (!post) {
        return std::nullopt; // PostPass::create printed the reason
    }

    std::optional<UiPass> ui = UiPass::create(assetRoot);
    if (!ui) {
        return std::nullopt; // UiPass::create printed the reason
    }

    return Renderer{std::move(*sky), std::move(*objects), std::move(*post), std::move(*ui)};
}

void Renderer::beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera) {
    objects_.reloadIfChanged();
    sky_.reloadIfChanged();
    post_.reloadIfChanged();
    ui_.reloadIfChanged();

    // make or remake the target
    if (!sceneTarget_ || sceneTarget_->width() != framebufferWidth ||
        sceneTarget_->height() != framebufferHeight) {
        sceneTarget_ = RenderTarget::create(framebufferWidth, framebufferHeight);
    }

    if (sceneTarget_) {
        sceneTarget_->bind();
    }

    GL_CHECK(gl::Viewport(0, 0, framebufferWidth, framebufferHeight));

    const math::Vec3 horizon = atmosphere_.sky.horizon;
    GL_CHECK(gl::ClearColor(horizon.x, horizon.y, horizon.z, 1.0F));
    GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    const float aspect = framebufferHeight > 0 ? static_cast<float>(framebufferWidth) /
                                                     static_cast<float>(framebufferHeight)
                                               : 1.0F;
    view_ = {
        .viewProjection = camera.viewProjection(aspect),
        .eye = camera.position,
        .zNear = camera.zNear,
        .zFar = camera.zFar,
        .aspect = aspect,
        .framebufferHeight = framebufferHeight,
    };

    objects_.clear();
    ui_.clear();
    uiOffset_ = math::Vec2(0.0F, 0.0F);

    lastFrameStats_ = {};
}

FrameStats Renderer::endFrame() {
    if (!sceneTarget_) {
        return lastFrameStats_;
    }
    const RenderTarget& target = *sceneTarget_;

    // Into the target. beginFrame left the depth test and culling on.
    target.bind();
    sky_.draw(view_, atmosphere_.sky, fullScreenTriangle_);
    objects_.draw(view_, atmosphere_, lastFrameStats_);

    // Onto the window. The post pass turns the depth test off, and the two passes after it
    // rely on that; beginFrame turns it back on.
    RenderTarget::bindDefault();
    post_.draw(view_, atmosphere_.post, target, fullScreenTriangle_);
    objects_.drawWireframes(lastFrameStats_);
    ui_.draw(view_, lastFrameStats_);

    return lastFrameStats_;
}

const FrameStats& Renderer::lastFrameStats() const noexcept {
    return lastFrameStats_;
}

float Renderer::canvasWidth() const noexcept {
    return kCanvasHeight * view_.aspect;
}

void Renderer::submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix) {
    objects_.submit(mesh, modelMatrix);
    ++lastFrameStats_.submitted;
}

void Renderer::submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix) {
    objects_.submitWireframe(mesh, modelMatrix);
    ++lastFrameStats_.wireframes;
}

void Renderer::submitUi(const UiQuad& quad) {
    UiQuad moved = quad;
    moved.origin = math::Vec2(quad.origin.x + uiOffset_.x, quad.origin.y + uiOffset_.y);
    ui_.submit(moved);
    ++lastFrameStats_.uiQuads;
}

void Renderer::setUiOffset(math::Vec2 offset) noexcept {
    uiOffset_ = offset;
}

void Renderer::setAtmosphere(const Atmosphere& atmosphere) noexcept {
    atmosphere_ = atmosphere;
}

void Renderer::setBrightnessZones(std::span<const BrightnessZone> zones) noexcept {
    objects_.setBrightnessZones(zones);
}

void Renderer::setPointLights(std::span<const PointLight> lights) noexcept {
    objects_.setPointLights(lights);
}

Renderer::Renderer(SkyPass sky, ObjectPass objects, PostPass post, UiPass ui)
    : sky_{std::move(sky)}, objects_{std::move(objects)}, post_{std::move(post)},
      ui_{std::move(ui)} {}

} // namespace engine
