#include "engine/font.hpp"

#include "engine/io.hpp"
#include "engine/parsing.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <span>
#include <system_error>
#include <utility>

namespace engine {

namespace {

/** Prints "<name>:<line>: <message>" for a bad line. */
std::optional<Font> fail(std::string_view name, int line, std::string_view message) {
    std::cerr << parseError(name, line, message) << "\n";
    return std::nullopt;
}

/** Prints "<name>: <message>" for something wrong with the file as a whole. */
std::optional<Font> fail(std::string_view name, std::string_view message) {
    std::cerr << parseError(name, message) << "\n";
    return std::nullopt;
}

/**
 * Reads the next `out.size()` tokens of `line` as finite floats and advances past them. False
 * when one is missing, is not a number, or is an infinity or a NaN, which from_chars accepts.
 */
bool readNumbers(std::string_view& line, std::span<float> out) {
    for (float& value : out) {
        if (!parseNumber(nextToken(line), value) || !std::isfinite(value)) {
            return false;
        }
    }
    return true;
}

} // namespace

std::string Font::parseFontLine(std::string_view line, Font& font, ParseState& state) {
    if (state.fontSeen) {
        return "a second font line";
    }

    // font <em> <spread> <atlas w> <atlas h> <ascent> <descent> <cap height> <x height>
    std::array<float, 8> numbers{};
    if (!readNumbers(line, numbers)) {
        return "font line needs 8 numbers";
    }
    if (!nextToken(line).empty()) {
        return "unexpected extra tokens";
    }
    const auto [em, spread, atlasWidth, atlasHeight, ascent, descent, capHeight, xHeight] = numbers;
    static_cast<void>(xHeight); // checked as a number, and not kept: nothing draws with it

    // Everything a glyph or a text size is divided by.
    if (em <= 0.0F || atlasWidth <= 0.0F || atlasHeight <= 0.0F || capHeight <= 0.0F) {
        return "em, atlas size and cap height must be above zero";
    }
    // ui.frag turns a texel's value into a distance with the renderer's constant, not with
    // this file's number: an atlas built with another spread would draw too bold or too thin.
    if (spread != Renderer::kUiAtlasSpread) {
        return "spread differs from Renderer::kUiAtlasSpread";
    }

    font.emTexels_ = em;
    font.ascent_ = ascent;
    font.descent_ = descent;
    font.capHeight_ = capHeight;
    state.atlasWidth = atlasWidth;
    state.atlasHeight = atlasHeight;
    state.fontSeen = true;
    return {};
}

std::string Font::parseGlyphLine(std::string_view line, Font& font, ParseState& state) {
    if (!state.fontSeen) {
        return "glyph line before the font line"; // its cell cannot be converted yet
    }

    // glyph <code> <x> <y> <w> <h> <left> <bottom> <advance>
    int code{0};
    if (!parseNumber(nextToken(line), code)) {
        return "bad glyph code";
    }
    const int lastCode = kFirstCode + static_cast<int>(kGlyphCount) - 1;
    if (code < kFirstCode || code > lastCode) {
        return "glyph code " + std::to_string(code) + " is outside " + std::to_string(kFirstCode) +
               " to " + std::to_string(lastCode);
    }
    const auto index = static_cast<std::size_t>(code - kFirstCode);
    const std::string label = "glyph " + std::to_string(code);
    if (state.seen[index]) {
        return label + " is given twice";
    }

    std::array<float, 7> numbers{};
    if (!readNumbers(line, numbers)) {
        return label + " needs 7 numbers after its code";
    }
    if (!nextToken(line).empty()) {
        return "unexpected extra tokens";
    }
    const auto [x, y, width, height, left, bottom, advance] = numbers;

    if (x < 0.0F || y < 0.0F || width < 0.0F || height < 0.0F || x + width > state.atlasWidth ||
        y + height > state.atlasHeight) {
        return label + " leaves the atlas";
    }
    if (advance < 0.0F) {
        return label + " has a negative advance";
    }

    // Texels to texture coordinates and to em, once, so drawing only multiplies by the text's
    // size. `y` counts from the atlas' bottom row, as GL does: no flip.
    font.glyphs_[index] = Glyph{
        .cell = math::Vec4(x / state.atlasWidth, y / state.atlasHeight, width / state.atlasWidth,
                           height / state.atlasHeight),
        .size = math::Vec2(width / font.emTexels_, height / font.emTexels_),
        .offset = math::Vec2(left, bottom),
        .advance = advance,
    };
    state.seen[index] = true;
    return {};
}

std::string Font::parseLine(std::string_view line, Font& font, ParseState& state) {
    const std::string_view keyword = nextToken(line);
    if (keyword.empty() || keyword.front() == '#') {
        return {}; // a blank line or a comment
    }
    if (keyword == "font") {
        return parseFontLine(line, font, state);
    }
    if (keyword == "glyph") {
        return parseGlyphLine(line, font, state);
    }
    return "unknown keyword '" + std::string(keyword) + "'";
}

std::optional<Font> Font::parse(std::string_view data, std::string_view name) {
    Font font;
    ParseState state;
    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = parseLine(nextLine(data), font, state); !reason.empty()) {
            return fail(name, lineNumber, reason);
        }
    }

    // A file that ends early is wrong as a whole, not on one of its lines.
    if (!state.fontSeen) {
        return fail(name, "no font line");
    }
    for (std::size_t i = 0; i < kGlyphCount; ++i) {
        if (!state.seen[i]) {
            return fail(name, "no glyph line for code " +
                                  std::to_string(kFirstCode + static_cast<int>(i)));
        }
    }
    return font;
}

std::optional<Font> Font::load(const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> data = readTextFile(path, ec);
    if (!data) {
        std::cerr << readFileError(path, ec) << "\n";
        return std::nullopt;
    }
    return parse(*data, path.string());
}

const Font::Glyph& Font::glyphOf(char c) const noexcept {
    int code = static_cast<unsigned char>(c) - kFirstCode;
    if (code < 0 || std::cmp_greater_equal(code, kGlyphCount)) {
        code = '?' - kFirstCode; // a character outside the table draws as '?'
    }
    return glyphs_[code];
}

float Font::width(std::string_view text, float capHeight) const noexcept {
    const float em = capHeight / capHeight_; // canvas units per em
    float pen{0.0F};
    for (const char c : text) {
        pen += glyphOf(c).advance * em;
    }
    return pen;
}

void Font::draw(Renderer& renderer, std::string_view text, math::Vec2 anchor, float capHeight,
                math::Vec4 color, Align align, float weight) const {
    // Every length of a glyph is stored in em. `capHeight` is how tall the caller wants a
    // capital, `capHeight_` how tall one is in em: their ratio is one em in canvas units.
    const float em = capHeight / capHeight_;

    // The pen walks along the baseline, from the line's left end. Its y never changes.
    float pen = anchor.x;
    if (align == Align::Center) {
        pen -= width(text, capHeight) / 2.0F;
    } else if (align == Align::Right) {
        pen -= width(text, capHeight);
    }

    for (const char c : text) {
        const Glyph& glyph = glyphOf(c);
        // A blank glyph, the space, has a cell of no size: it moves the pen and draws nothing.
        if (glyph.size.x > 0.0F && glyph.size.y > 0.0F) {
            renderer.submitUi({
                // The cell holds the glyph and a margin around it, so its corner sits left of
                // the pen and below the baseline: the offset is negative.
                .origin = math::Vec2(pen + (glyph.offset.x * em), anchor.y + (glyph.offset.y * em)),
                .size = math::Vec2(glyph.size.x * em, glyph.size.y * em),
                .fill = color,
                .fillRight = color, // a gradient would run across each letter, not the line
                .border = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
                .borderWidth = 0.0F,
                .radius = 0.0F,
                .cut = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
                .source = UiSource::Glyph,
                .cell = glyph.cell,
                .weight = weight * emTexels_, // em, as the caller thinks, to the atlas' texels
            });
        }
        pen += glyph.advance * em;
    }
}

} // namespace engine
