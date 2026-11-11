#pragma once

#include "engine/mesh.hpp"
#include "engine/renderer.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace game {

/**
 * The text on the HUD canvas, from the glyph meshes in assets/hud/: the distance meter and the
 * score in the top-right corner, and centred lines of capitals and digits for the screens.
 */
class Hud {
public:
    static constexpr float kGlyphHeight{6.0F};  // canvas units (6 % of the window height)
    static constexpr float kAdvanceShare{0.8F}; // glyph advance as a share of its height
    static constexpr float kAdvance{kAdvanceShare * kGlyphHeight}; // canvas units, the meter's
    static constexpr float kMargin{3.0F};         // canvas units from top and right
    static constexpr std::size_t kMaxDigits{9};   // longer values clamp to all nines
    static constexpr std::size_t kDigitCount{10}; // 0..9
    static constexpr int kMaxValue{999'999'999};  // kMaxDigits nines
    static constexpr float kGlyphCellWidth{0.6F}; // glyph width as a share of its height
    static constexpr float kRowGap{1.5F}; // canvas units between the distance and score rows
    static constexpr std::size_t kLetterCount{26};   // A..Z
    static constexpr std::size_t kMaxTextLength{24}; // glyphs and gaps in one drawText line

    /**
     * Loads the ten digit meshes, the 'm' and the 26 letters; prints the reason and returns
     * nullopt on failure.
     */
    [[nodiscard]] static std::optional<Hud> load(const std::filesystem::path& assetRoot);

    Hud(const Hud&) = delete;
    Hud(Hud&&) noexcept = default;

    Hud& operator=(const Hud&) = delete;
    Hud& operator=(Hud&&) noexcept = default;

    ~Hud() = default;

    /**
     * Submits "<meters> m", right-aligned in the top-right corner. Negative values clamp to 0, more
     * than kMaxDigits digits clamp to all nines. Never allocates.
     */
    void drawDistance(engine::Renderer& renderer, float meters) const;
    /** Submits the score, digits only, right-aligned under the distance. Never allocates. */
    void drawScore(engine::Renderer& renderer, int score) const;
    /**
     * Submits `text` with its middle at `center` (canvas units), glyphs `height` units tall.
     * Draws A-Z and 0-9; a space or any other character leaves a gap; longer than
     * kMaxTextLength is cut. Never allocates.
     */
    void drawText(engine::Renderer& renderer, std::string_view text, math::Vec2 center,
                  float height) const;
    /** Canvas width of `length` glyphs `height` tall; the last has no gap after it. */
    [[nodiscard]] static float textWidth(std::size_t length, float height) noexcept;

    /**
     * Computes the layout of `digits` on a row of the HUD canvas, writing the glyph origins into
     * `origins`. Returns the number of glyphs (digits plus the 'm' if `withUnit` is true). Never
     * allocates.
     */
    [[nodiscard]] static std::size_t layout(float canvasWidth, std::span<const int> digits,
                                            std::array<math::Vec2, kMaxDigits + 1>& origins,
                                            int row = 0, bool withUnit = true) noexcept;

    /**
     * Writes the decimal digits of `value`, units first, into `out`; returns how many (>= 1).
     * Negative clamps to 0, more than kMaxDigits digits clamps to all nines. Never allocates.
     */
    [[nodiscard]] static std::size_t digitsOf(int value, std::array<int, kMaxDigits>& out) noexcept;

private:
    explicit Hud(std::vector<engine::Mesh> digitMeshes, engine::Mesh mMesh,
                 std::vector<engine::Mesh> letterMeshes);

    /** The mesh for `glyph`: a digit or a capital; null for a space and anything else. */
    [[nodiscard]] const engine::Mesh* glyphMesh(char glyph) const noexcept;

    /**
     * Lays out and submits `digits` (units first) on `row`, the 'm' first when `withUnit`. Never
     * allocates.
     */
    void drawGlyphs(engine::Renderer& renderer, std::span<const int> digits, int row,
                    bool withUnit) const noexcept;

    std::vector<engine::Mesh> digitMeshes_;
    engine::Mesh mMesh_;
    std::vector<engine::Mesh> letterMeshes_; // 'A' first
};

} // namespace game
