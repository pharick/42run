#pragma once

#include "engine/gpu/mesh.hpp"
#include "engine/gpu/shader.hpp"
#include "engine/gpu/texture.hpp"
#include "engine/math/mat4.hpp"
#include "engine/render/frame_stats.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/scene.hpp"

#include <GL/glcorearb.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace engine {

/**
 * The meshes of the world: the lit list, and the debug wireframes drawn through the same
 * shader. Owns the objects shader, the palette and the emissive light mask, both lists, and
 * the brightness zones and point lights of the frame. Submitted meshes are referenced, not
 * copied, and must outlive the draws.
 */
class ObjectPass {
public:
    static constexpr std::size_t kMaxBrightnessZones{16}; // the shader's array size
    static constexpr float kBrightnessBlend{4.0F};        // m, total width of the zone edge
    static constexpr std::size_t kMaxPointLights{64};     // the shader's array size

    /**
     * Loads the objects shader, the palette and the emissive light mask from `assetRoot`;
     * prints the reason and returns nullopt on failure. Needs a current GL context.
     */
    [[nodiscard]] static std::optional<ObjectPass> create(const std::filesystem::path& assetRoot);

    /** Reloads the shader when one of its files changed. */
    void reloadIfChanged();
    /** Empties both lists; the zones and the lights stay. Never allocates. */
    void clear() noexcept;
    /**
     * Queues a lit mesh for draw(); `mesh` must stay alive until then. Allocates only past
     * kListCapacity items.
     */
    void submit(const Mesh& mesh, const math::Mat4& modelMatrix);
    /** Queues a mesh for drawWireframes(); `mesh` must stay alive until then. */
    void submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix);
    /**
     * The zones draw() lights the meshes with; copied, the first kMaxBrightnessZones if there
     * are more. Outside every zone brightness is 1. Never allocates.
     */
    void setBrightnessZones(std::span<const BrightnessZone> zones) noexcept;
    /**
     * The point lights draw() lights the meshes with; copied, the first kMaxPointLights if there
     * are more. Never allocates.
     */
    void setPointLights(std::span<const PointLight> lights) noexcept;

    /**
     * Sorts the lit list by VAO and draws it twice into the bound framebuffer: every opaque
     * range, then the blended tails with blending on and depth writes off. Reads the light
     * direction, the fog and the fog color, the sky's horizon, from `atmosphere`. Expects the
     * depth test and culling on. Leaves blending off and depth writes on.
     */
    void draw(const FrameView& view, const Atmosphere& atmosphere, FrameStats& stats);
    /**
     * Draws the wireframe list as lines with no culling and no brightness zones, lights or fog.
     * Call it after draw() of the same frame: it keeps the view-projection uploaded there.
     * Expects the depth test off, so the lines show on top. Leaves filled polygons and culling
     * on.
     */
    void drawWireframes(FrameStats& stats);

private:
    static constexpr std::size_t kListCapacity{2048}; // items reserved per list; more allocates

    /** The part of each mesh a list draws. */
    enum class IndexRange : std::uint8_t { All, Opaque, Blended };

    /** One queued draw; `mesh` is borrowed from the caller. */
    struct DrawItem {
        const Mesh* mesh{};
        math::Mat4 modelMatrix;
    };

    explicit ObjectPass(ShaderProgram shader, Texture palette, Texture emissiveLightMask);

    /**
     * Draws `range` of each item with the current program, rebinding the VAO only when it
     * changes. Skips an item whose range is empty.
     */
    void drawList(std::span<const DrawItem> items, IndexRange range, GLuint& boundVao,
                  FrameStats& stats);

    ShaderProgram shader_;
    Texture palette_;
    /** Palette layout: red is 1 where the swatch is unlit, green is the swatch's opacity. */
    Texture emissiveLightMask_;
    std::vector<DrawItem> litList_;
    std::vector<DrawItem> wireframeList_;
    std::array<BrightnessZone, kMaxBrightnessZones> brightnessZones_{};
    std::size_t brightnessZoneCount_{0};
    std::array<PointLight, kMaxPointLights> pointLights_{};
    std::size_t pointLightCount_{0};
};

} // namespace engine
