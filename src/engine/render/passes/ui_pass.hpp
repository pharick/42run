#pragma once

#include "engine/data/primitives.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/gpu/shader.hpp"
#include "engine/gpu/texture.hpp"
#include "engine/render/frame_stats.hpp"
#include "engine/render/passes/frame_view.hpp"
#include "engine/render/ui_quad.hpp"

#include <filesystem>
#include <optional>
#include <vector>

namespace engine {

/**
 * The interface: rectangles, glyphs and pictures on a virtual canvas kCanvasHeight units high,
 * drawn last in submit order. Owns the ui shader, the font atlas, the picture atlas, the unit
 * quad and the quad list.
 */
class UiPass {
public:
    static constexpr float kCanvasHeight{100.0F}; // canvas units; the width is this * aspect
    static constexpr float kUiAtlasSpread{8.0F};  // the spread of the font atlas in atlas texels

    /**
     * Loads the ui shader, the font atlas (fonts/ui.bmp) and the picture atlas
     * (images/portraits.bmp) from `assetRoot`; prints the reason and returns nullopt on failure.
     * Needs a current GL context.
     */
    [[nodiscard]] static std::optional<UiPass> create(const std::filesystem::path& assetRoot);

    /** Reloads the shader when one of its files changed. */
    void reloadIfChanged();
    /** Empties the quad list. Never allocates. */
    void clear() noexcept;
    /** Queues a quad for draw(); it is copied. Allocates only past kListCapacity quads. */
    void submit(const UiQuad& quad);
    /**
     * Draws the queued quads in submit order into the bound framebuffer with blending on, and
     * counts each in `stats`. Expects the depth test off. Leaves blending off and no VAO bound.
     */
    void draw(const FrameView& view, FrameStats& stats);

private:
    static constexpr std::size_t kListCapacity{2048}; // quads reserved; more allocates

    explicit UiPass(ShaderProgram shader, Texture fontMap, Texture pictureMap);

    ShaderProgram shader_;
    Texture fontMap_;    // the font's distance field; a Glyph quad reads it
    Texture pictureMap_; // painted pictures side by side; a Picture quad reads a cell of it
    Mesh unitQuad_{engine::unitQuad()};
    std::vector<UiQuad> quads_;
};

} // namespace engine
