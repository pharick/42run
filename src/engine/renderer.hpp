#pragma once

#include "engine/camera.hpp"
#include "engine/lighting.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh.hpp"
#include "engine/primitives.hpp"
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
    int drawCalls{};    // glDrawElements calls, all three lists
    int blendedDraws{}; // of drawCalls, the glass pass
    int vaoBinds{};     // VAO switches; low when meshes sort well
    int wireframes{};   // submitWireframe calls
    int hudElements{};  // submitHud calls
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

/**
 * Draws one frame: the full-screen sky triangle, then three submit lists. The lit meshes, sorted
 * by VAO, take two passes: every opaque index range, then the blended tails with blending on and
 * depth writes off. Debug wireframes and HUD glyphs, on a virtual canvas kHudHeight units high,
 * follow. Per frame: beginFrame, submit*, endFrame. Submitted meshes are referenced, not copied,
 * and must outlive endFrame. Needs a current GL context.
 */
class Renderer {
public:
    static constexpr int kDefaultDrawListCapacity{2048}; // reserved per list; frames never allocate
    static constexpr float kHudHeight{100.0F}; // HUD canvas height; width is kHudHeight * aspect
    static constexpr std::size_t kMaxBrightnessZones{16}; // the shader's array size
    static constexpr float kBrightnessBlend{4.0F};        // m, total width of the zone edge
    static constexpr std::size_t kMaxPointLights{64};     // the shader's array size
    static constexpr float kNoFog{1.0e9F};                // start and end for an unfogged pass

    /** The part of each mesh a list draws. */
    enum class IndexRange : std::uint8_t { All, Opaque, Blended };

    /**
     * Loads the objects and sky shaders, palette and emissive light mask from `assetRoot`; prints
     * the reason and returns nullopt on failure.
     */
    [[nodiscard]] static std::optional<Renderer> create(const std::filesystem::path& assetRoot);

    Renderer(const Renderer&) = delete;
    Renderer(Renderer&&) noexcept = default;

    Renderer& operator=(const Renderer&) = delete;
    Renderer& operator=(Renderer&&) noexcept = default;

    ~Renderer() = default;

    /**
     * Starts a frame: hot-reloads the shaders if changed, sets the viewport, clears with the
     * clear color, takes the view-projection from `camera` and empties the three lists.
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
    /** Draws the sky, then the three lists in order, and returns this frame's counters. */
    FrameStats endFrame();

    [[nodiscard]] const FrameStats& lastFrameStats() const noexcept;
    /** HUD canvas width in canvas units: kHudHeight * aspect of the last beginFrame. */
    [[nodiscard]] float hudWidth() const noexcept;

    /** The sky the next endFrame draws behind everything and fogs toward. */
    void setSky(const Sky& sky) noexcept;
    void setLight(const DirectionalLight& light) noexcept;

private:
    /** One queued draw; `mesh` is borrowed from the caller. */
    struct DrawItem {
        const Mesh* mesh{};
        math::Mat4 modelMatrix;
    };

    Renderer(ShaderProgram objectsShaderProgram, ShaderProgram skyShaderProgram,
             Texture paletteTexture, Texture emissiveLightMask);

    /**
     * Draws `range` of each item with the current program, rebinding the VAO only when it
     * changes. Skips an item whose range is empty.
     */
    void drawList(std::span<const DrawItem> items, IndexRange range, GLuint& boundVao);

    ShaderProgram objectsShaderProgram_;
    ShaderProgram skyShaderProgram_;
    Mesh fullScreenTriangleMesh_{engine::fullScreenTriangle()};
    Texture paletteTexture_;
    /** Palette layout: red is 1 where the swatch is unlit, green is the swatch's opacity. */
    Texture emissiveLightMask_;
    math::Mat4 viewProjectionMatrix_{math::Mat4::identity()};
    std::vector<DrawItem> drawList_;
    std::vector<DrawItem> wireframeList_;
    std::vector<DrawItem> hudList_;
    FrameStats lastFrameStats_{};
    DirectionalLight light_{kDefaultLight};
    std::array<BrightnessZone, kMaxBrightnessZones> brightnessZones_{};
    std::size_t brightnessZoneCount_{0};
    std::array<PointLight, kMaxPointLights> pointLights_{};
    std::size_t pointLightCount_{0};
    math::Vec3 cameraPosition_{}; // eye of the last beginFrame, m
    Sky sky_; // the sky for the next endFrame, drawn behind everything and fogged toward
    float fogStart_{kNoFog}; // m
    float fogEnd_{kNoFog};   // m
    float aspectRatio_{1.0F};
};

} // namespace engine
