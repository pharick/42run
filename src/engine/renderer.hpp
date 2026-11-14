#pragma once

#include "engine/camera.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/render_target.hpp"
#include "engine/shader.hpp"
#include "engine/texture.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace engine {

/** Counters for one frame, reset by beginFrame and complete after endFrame. */
struct FrameStats {
    int submitted{};    // submitMesh calls
    int drawCalls{};    // glDrawElements calls, all three lists and the interface quads
    int blendedDraws{}; // of drawCalls, the glass pass
    int vaoBinds{};     // VAO switches; low when meshes sort well
    int wireframes{};   // submitWireframe calls
    int hudElements{};  // submitHud calls
    int uiQuads{};      // submitUi calls
};

/** A stretch of the world along z with one brightness; its edges blend over kBrightnessBlend. */
struct BrightnessZone {
    float zStart{0.0F}; // m, far edge (-z side)
    float zEnd{0.0F};   // m, near edge
    float value{1.0F};  // 1 full sun; scales the lit term, not emissive swatches
};

/** A point light for the next endFrame, world space. */
struct PointLight {
    math::Vec3 position; // m
    math::Vec3 color;    // linear rgb, intensity folded in
    float radius{0.0F};  // m, reach
};

/** The sky's three colors, linear rgb; the horizon is also the fog color. */
struct Sky {
    math::Vec3 zenith;  // straight up
    math::Vec3 horizon; // at eye level
    math::Vec3 ground;  // below the horizon
};

/** What the post pass does to the finished scene; the defaults change nothing. */
struct PostSettings {
    float vignette{0.0F};                          // 0 no vignette, 1 corners black
    float saturation{1.0F};                        // 0 gray, 1 unchanged
    float contrast{1.0F};                          // 1 unchanged, pivots on mid gray
    math::Vec3 tint{math::Vec3(1.0F, 1.0F, 1.0F)}; // multiplied in last, linear rgb
    float outline{0.0F};                           // 0 no line, 1 full line
    float outlineStart{20.0F};                     // m from the eye, full line up to here
    float outlineEnd{45.0F};                       // m from the eye, no line from here on
};

/** Where a UiQuad's edge comes from. ui.frag reads it as an int, so the order is part of it. */
enum class UiSource : std::uint8_t {
    Shape, // the rectangle's own distance: radius, cuts, outline
    Glyph, // the font atlas' distance inside `cell`
};

/** One rectangle of the interface, in HUD canvas units, origin bottom-left. */
struct UiQuad {
    math::Vec2 origin;       // bottom-left corner
    math::Vec2 size;         // width and height
    math::Vec4 fill;         // rgba at the left edge, straight alpha
    math::Vec4 fillRight;    // rgba at the right edge
    math::Vec4 border;       // rgba of the outline
    float borderWidth{0.0F}; // canvas units, inside the edge
    float radius{0.0F};      // canvas units, every corner
    /** The 45 degree cut of each corner: top left, top right, bottom right, bottom left. */
    math::Vec4 cut;                   // canvas units
    UiSource source{UiSource::Shape}; // where the edge comes from
    /** A glyph's cell in the font atlas, in texture coordinates: x, y, width, height. */
    math::Vec4 cell{math::Vec4(0.0F, 0.0F, 0.0F, 0.0F)};
    float weight{0.0F}; // a glyph's, atlas texels; positive is bolder
};

/**
 * Draws one frame in two parts. Into an off-screen target the size of the window: the
 * full-screen sky triangle, then the lit meshes sorted by VAO in two passes, every opaque index
 * range and then the blended tails with blending on and depth writes off. Onto the window: that
 * picture through the post shader, then debug wireframes, then the interface quads in submit
 * order with blending on and the HUD glyphs over them, both on a virtual canvas kHudHeight units
 * high. The post pass touches none of the three. Per frame: beginFrame, submit*, endFrame.
 * Submitted meshes are referenced, not copied, and must outlive endFrame; interface quads are
 * copied. Needs a current GL context.
 */
class Renderer {
public:
    static constexpr int kDefaultDrawListCapacity{2048}; // reserved per list; frames never allocate
    static constexpr float kHudHeight{100.0F}; // HUD canvas height; width is kHudHeight * aspect
    static constexpr std::size_t kMaxBrightnessZones{16}; // the shader's array size
    static constexpr float kBrightnessBlend{4.0F};        // m, total width of the zone edge
    static constexpr std::size_t kMaxPointLights{64};     // the shader's array size
    static constexpr float kNoFog{1.0e9F};                // start and end for an unfogged pass
    static constexpr float kUiAtlasSpread{8.0F}; // the spread of the font atlas in atlas texels
    /** Unit, world space, from the surface toward the light: normalized (0.4, 0.8, 0.45). */
    static constexpr math::Vec3 kDefaultLightDirection{math::Vec3(0.3995F, 0.7990F, 0.4494F)};

    /** The part of each mesh a list draws. */
    enum class IndexRange : std::uint8_t { All, Opaque, Blended };

    /**
     * Loads the objects, sky, post and ui shaders, the font atlas, the palette and the emissive
     * light mask from `assetRoot`; prints the reason and returns nullopt on failure.
     */
    [[nodiscard]] static std::optional<Renderer> create(const std::filesystem::path& assetRoot);

    Renderer(const Renderer&) = delete;
    Renderer(Renderer&&) noexcept = default;

    Renderer& operator=(const Renderer&) = delete;
    Renderer& operator=(Renderer&&) noexcept = default;

    ~Renderer() = default;

    /**
     * Starts a frame: hot-reloads the shaders if changed, makes the off-screen target or
     * remakes it at a new size, binds and clears it, takes the view-projection from `camera` and
     * empties all queued draw lists. A 0 x 0 framebuffer (a minimised window) gets no target, and
     * that frame's endFrame draws nothing.
     */
    void beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera);
    /** Queues a lit mesh for endFrame; `mesh` must stay alive until then. */
    void submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix);
    /** Queues a mesh drawn as lines, no depth test or culling, on top of the scene. */
    void submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix);
    /**
     * Queues a mesh in HUD canvas units: x in [0, hudWidth()], y in [0, kHudHeight], origin
     * bottom-left.
     */
    void submitHud(const Mesh& mesh, const math::Mat4& modelMatrix);
    /**
     * Queues a rectangle of the interface, drawn in submit order under the HUD glyphs.
     * The quad is copied.
     */
    void submitUi(const UiQuad& quad);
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
    /**
     * Linear fog from the eye: none up to start, the sky's horizon color from end on,
     * linear in between.
     */
    void setFog(float start, float end) noexcept;
    /** The post settings the next endFrame applies. */
    void setPost(const PostSettings& post) noexcept;
    /**
     * Draws the sky and the lit list into the target, the target through the post shader onto
     * the window, then the wireframe list, the interface quads and the HUD list on top; returns
     * this frame's counters.
     */
    FrameStats endFrame();

    [[nodiscard]] const FrameStats& lastFrameStats() const noexcept;
    /** HUD canvas width in canvas units: kHudHeight * aspect of the last beginFrame. */
    [[nodiscard]] float hudWidth() const noexcept;

    /** The sky the next endFrame draws behind everything and fogs toward. */
    void setSky(const Sky& sky) noexcept;
    /** The direction toward the light for the next endFrame: unit length, world space. */
    void setLightDirection(math::Vec3 direction) noexcept;

private:
    /** One queued draw; `mesh` is borrowed from the caller. */
    struct DrawItem {
        const Mesh* mesh{};
        math::Mat4 modelMatrix;
    };

    Renderer(ShaderProgram objectsShaderProgram, ShaderProgram skyShaderProgram,
             ShaderProgram postShaderProgram, ShaderProgram uiShaderProgram, Texture paletteTexture,
             Texture emissiveLightMask, Texture uiFontMap);

    /**
     * Draws `range` of each item with the current program, rebinding the VAO only when it
     * changes. Skips an item whose range is empty.
     */
    void drawList(std::span<const DrawItem> items, IndexRange range, GLuint& boundVao);

    // The passes of endFrame, in call order. Each relies on the GL state the one before leaves.

    /** Draws the sky triangle into the bound scene target, with the depth test off for it. */
    void renderSky();
    /**
     * Sorts the lit list by VAO and draws it twice: every opaque range, then the blended tails
     * with blending on and depth writes off. Leaves blending off and depth writes on.
     */
    void renderObjects();
    /**
     * Binds the window's framebuffer and draws `target` through the post shader. Leaves the depth
     * test off for the three passes after it.
     */
    void renderPostProcessing(const RenderTarget& target);
    /**
     * Draws the wireframe list as lines with no culling and no brightness zones, lights or fog, so
     * it shows on top of the scene. Leaves filled polygons and culling on.
     */
    void renderWireframes();
    /**
     * Draws the interface quads in submit order on the HUD canvas, with blending on. Leaves
     * blending off and no VAO bound.
     */
    void renderUi();
    /**
     * Draws the HUD glyphs with the objects program on the HUD canvas. Turns the depth test and
     * depth writes back on for the next frame.
     */
    void renderHud();

    ShaderProgram objectsShaderProgram_;
    ShaderProgram skyShaderProgram_;
    ShaderProgram postShaderProgram_;
    ShaderProgram uiShaderProgram_;
    /** The scene's off-screen target; empty before the first beginFrame and at 0 x 0. */
    std::optional<RenderTarget> sceneTarget_;
    Mesh fullScreenTriangleMesh_{engine::fullScreenTriangle()};
    Mesh unitQuadMesh_{engine::unitQuad()};
    Texture paletteTexture_;
    /** Palette layout: red is 1 where the swatch is unlit, green is the swatch's opacity. */
    Texture emissiveLightMask_;
    Texture uiFontMap_;
    math::Mat4 viewProjectionMatrix_{math::Mat4::identity()};
    std::vector<DrawItem> drawList_;
    std::vector<DrawItem> wireframeList_;
    std::vector<DrawItem> hudList_;
    std::vector<UiQuad> uiQuads_;
    FrameStats lastFrameStats_{};
    math::Vec3 lightDirection_{kDefaultLightDirection};
    std::array<BrightnessZone, kMaxBrightnessZones> brightnessZones_{};
    std::size_t brightnessZoneCount_{0};
    std::array<PointLight, kMaxPointLights> pointLights_{};
    std::size_t pointLightCount_{0};
    math::Vec3 cameraPosition_{}; // eye of the last beginFrame, m
    Sky sky_; // the sky for the next endFrame, drawn behind everything and fogged toward
    PostSettings postSettings_; // the post-processing settings for the next endFrame
    float fogStart_{kNoFog};    // m
    float fogEnd_{kNoFog};      // m
    float aspectRatio_{1.0F};
    int framebufferHeight_{0}; // pixels, of the last beginFrame
    float zNear_{0.1F};        // m, of the last beginFrame
    float zFar_{100.0F};       // m, of the last beginFrame
};

} // namespace engine
