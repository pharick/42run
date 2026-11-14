#pragma once

#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace engine {

/** The interface font: the metrics of fonts/ui.txt, and text drawn as UiQuads. */
class Font {
public:
    /** Where a line sits against its anchor's x. */
    enum class Align : std::uint8_t {
        Left,
        Center,
        Right,
    };

    /**
     * Parses the text of ui.txt; `name` labels diagnostics. On a bad line prints
     * "<name>:<line>: <reason>", on a file with no font line or a glyph missing
     * "<name>: <reason>", and returns nullopt.
     */
    [[nodiscard]] static std::optional<Font> parse(std::string_view data, std::string_view name);
    /** readTextFile + parse; prints the reason and returns nullopt on error. */
    [[nodiscard]] static std::optional<Font> load(const std::filesystem::path& path);

    /** The width of `text`, canvas units, with capitals `capHeight` high. Never allocates. */
    [[nodiscard]] float width(std::string_view text, float capHeight) const noexcept;
    /**
     * Queues one quad per inked character. `anchor` is on the baseline, canvas units.
     * A character outside ASCII 32 to 126 draws as '?'.
     */
    void draw(engine::Renderer& renderer, std::string_view text, math::Vec2 anchor, float capHeight,
              math::Vec4 color, Align align = Align::Left, float weight = 0.0F) const;

private:
    static constexpr int kFirstCode{32};          // the space
    static constexpr std::size_t kGlyphCount{95}; // ASCII 32 to 126 inclusive

    /** One character, ready to draw: nothing is left to divide by the atlas' size. */
    struct Glyph {
        math::Vec4 cell;     // atlas cell in texture coordinates: x, y, width, height
        math::Vec2 size;     // em, the quad; zero for a blank glyph
        math::Vec2 offset;   // em, from the pen on the baseline to the quad's bottom-left
        float advance{0.0F}; // em, how far the pen moves
    };

    /** What parse() needs only while it reads; gone once the Font is built. */
    struct ParseState {
        float atlasWidth{0.0F};               // texels, 0 until the font line
        float atlasHeight{0.0F};              // texels
        bool fontSeen{false};                 // the font line has been read
        std::array<bool, kGlyphCount> seen{}; // a glyph line arrived for this index
    };

    Font() = default; // parse() fills it in

    /**
     * Parses one line into `font`. Returns why it is bad, or an empty string. Blank lines and
     * lines that start with '#' are skipped.
     */
    [[nodiscard]] static std::string parseLine(std::string_view line, Font& font,
                                               ParseState& state);
    /** The rest of a `font` line, after its keyword; returns as parseLine does. */
    [[nodiscard]] static std::string parseFontLine(std::string_view line, Font& font,
                                                   ParseState& state);
    /** The rest of a `glyph` line, after its keyword; returns as parseLine does. */
    [[nodiscard]] static std::string parseGlyphLine(std::string_view line, Font& font,
                                                    ParseState& state);

    /** The glyph of `c`, or the one of '?' for a character outside ASCII 32 to 126. */
    [[nodiscard]] const Glyph& glyphOf(char c) const noexcept;

    std::array<Glyph, kGlyphCount> glyphs_{}; // indexed by code - kFirstCode
    float capHeight_{1.0F};                   // em
    float ascent_{0.0F};                      // em above the baseline
    float descent_{0.0F};                     // em below the baseline
    float emTexels_{1.0F};                    // atlas texels per em
};

} // namespace engine
