#pragma once

#include "engine/data/primitives.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/gpu/render_target.hpp"
#include "engine/math/mat4.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/frame_stats.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/passes/object_pass.hpp"
#include "engine/render/passes/post_pass.hpp"
#include "engine/render/passes/sky_pass.hpp"
#include "engine/render/passes/ui_pass.hpp"
#include "engine/render/scene.hpp"
#include "engine/render/ui_quad.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>

namespace engine {

/**
 * Draws one frame through four passes, in two parts. Into an off-screen target the size of the
 * window: the sky, then the lit meshes. Onto the window: that picture through the post pass,
 * then the debug wireframes, then the interface quads in submit order on a virtual canvas
 * kCanvasHeight units high. The post pass touches neither of the two.
 *
 * The renderer owns the frame: the target, the order of the passes and the counters. Each pass
 * owns its shader, its textures and its list (engine/render/passes/). Per frame: beginFrame, the
 * submits and the setters in any order, endFrame. Submitted meshes are referenced, not copied,
 * and must outlive endFrame; interface quads are copied. Needs a current GL context.
 */
class Renderer {
public:
    static constexpr float kCanvasHeight{UiPass::kCanvasHeight};   // interface canvas units
    static constexpr float kUiAtlasSpread{UiPass::kUiAtlasSpread}; // font atlas texels
    static constexpr std::size_t kMaxBrightnessZones{ObjectPass::kMaxBrightnessZones};
    static constexpr float kBrightnessBlend{ObjectPass::kBrightnessBlend}; // m
    static constexpr std::size_t kMaxPointLights{ObjectPass::kMaxPointLights};

    /**
     * Makes the four passes, each loading its shaders and textures from `assetRoot`; prints the
     * reason and returns nullopt on failure.
     */
    [[nodiscard]] static std::optional<Renderer> create(const std::filesystem::path& assetRoot);

    Renderer(const Renderer&) = delete;
    Renderer(Renderer&&) noexcept = default;

    Renderer& operator=(const Renderer&) = delete;
    Renderer& operator=(Renderer&&) noexcept = default;

    ~Renderer() = default;

    // The frame.

    /**
     * Starts a frame: hot-reloads the shaders if changed, makes the off-screen target or
     * remakes it at a new size, binds and clears it, takes the view-projection from `camera` and
     * empties all queued draw lists. A 0 x 0 framebuffer (a minimised window) gets no target, and
     * that frame's endFrame draws nothing.
     */
    void beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera);
    /**
     * Draws the sky and the lit list into the target, the target through the post shader onto
     * the window, then the wireframe list and the interface quads on top; returns this frame's
     * counters.
     */
    FrameStats endFrame();
    [[nodiscard]] const FrameStats& lastFrameStats() const noexcept;
    /** The interface canvas' width, canvas units: kCanvasHeight * aspect of the last beginFrame. */
    [[nodiscard]] float canvasWidth() const noexcept;

    // What the frame draws.

    /** Queues a lit mesh for endFrame; `mesh` must stay alive until then. */
    void submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix);
    /** Queues a mesh drawn as lines, no depth test or culling, on top of the scene. */
    void submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix);
    /**
     * Queues a rectangle of the interface, drawn last, in submit order. The quad is copied, and
     * moved by the offset of setUiOffset.
     */
    void submitUi(const UiQuad& quad);
    /**
     * Canvas units added to the origin of every interface quad submitted after this call: how
     * a screen slides in and out. beginFrame puts it back to (0, 0).
     */
    void setUiOffset(math::Vec2 offset) noexcept;

    // What the frame looks like. Each stays as set until it is set again.

    /** The sky, the fog, the light direction and the post settings of the next endFrame. */
    void setAtmosphere(const Atmosphere& atmosphere) noexcept;
    /**
     * The zones the next endFrame lights its meshes with; copied, the first kMaxBrightnessZones
     * if there are more. Outside every zone brightness is 1. Never allocates.
     */
    void setBrightnessZones(std::span<const BrightnessZone> zones) noexcept;
    /**
     * The point lights the next endFrame lights its meshes with; copied, the first
     * kMaxPointLights if there are more. Never allocates.
     */
    void setPointLights(std::span<const PointLight> lights) noexcept;

private:
    explicit Renderer(SkyPass sky, ObjectPass objects, PostPass post, UiPass ui);

    // The passes, in draw order; the object pass draws twice, its wireframes after the post pass.
    SkyPass sky_;
    ObjectPass objects_;
    PostPass post_;
    UiPass ui_;
    math::Vec2 uiOffset_{math::Vec2(0.0F, 0.0F)}; // canvas units, added to submitted quads

    /** The scene's off-screen target; empty before the first beginFrame and at 0 x 0. */
    std::optional<RenderTarget> sceneTarget_;
    Mesh fullScreenTriangle_{engine::fullScreenTriangle()}; // the sky's and the post pass's
    FrameView view_;        // the camera and the window of the last beginFrame
    Atmosphere atmosphere_; // the look of the next endFrame
    FrameStats lastFrameStats_{};
};

} // namespace engine
