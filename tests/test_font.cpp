// engine/font (M4.17b): the interface font. The first half pins the parser: what a good metrics
// file looks like, and one compiler-style line for every way a file can be wrong. The second
// half pins the pen: what Font::width measures and which quads Font::draw queues, read back from
// the uniforms the renderer uploads for them.
#include "engine/camera.hpp"
#include "engine/font.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/fake_gl.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using engine::Font;

namespace {

constexpr int kFirst = 32;
constexpr int kLast = 126;
constexpr const char* kFontLine = "font 64 8 1024 512 1.0 0.2 0.7 0.5";

// A cell 10 texels square per glyph, side by side along the bottom row of a 1024 x 512 atlas.
std::string glyphLine(int code) {
    return "glyph " + std::to_string(code) + " " + std::to_string((code - kFirst) * 10) +
           " 0 10 10 -0.125 -0.125 0.5";
}

// A whole good file: a comment on line 1, the font line on line 2, glyph `code` on line
// 3 + (code - 32).
std::vector<std::string> goodLines() {
    std::vector<std::string> lines{"# a comment", kFontLine};
    for (int code = kFirst; code <= kLast; ++code) {
        lines.push_back(glyphLine(code));
    }
    return lines;
}

constexpr std::size_t kFontIndex = 1; // into goodLines()

std::size_t indexOf(int code) {
    return 2 + static_cast<std::size_t>(code - kFirst);
}

std::string join(const std::vector<std::string>& lines, const std::string& ending = "\n") {
    std::string text;
    for (const std::string& line : lines) {
        text += line + ending;
    }
    return text;
}

// What a parse of `lines` printed; the parse must fail.
std::string errorOf(const std::vector<std::string>& lines) {
    const CaptureStderr err;
    const std::optional<Font> font = Font::parse(join(lines), "ui.txt");
    CHECK_FALSE(font.has_value());
    return err.str();
}

// The good file with one line replaced.
std::string errorWith(std::size_t index, const std::string& line) {
    std::vector<std::string> lines = goodLines();
    lines[index] = line;
    return errorOf(lines);
}

} // namespace

TEST_CASE("Font::parse reads a font line and ninety-five glyph lines", "[engine][font]") {
    SECTION("a good file parses and prints nothing") {
        const CaptureStderr err;
        CHECK(Font::parse(join(goodLines()), "ui.txt").has_value());
        CHECK(err.str().empty());
    }
    SECTION("blank lines, comments, tabs, extra spaces and CRLF endings are all fine") {
        std::vector<std::string> lines = goodLines();
        lines.insert(lines.begin() + 2, "");
        lines.insert(lines.begin() + 3, "   ");
        lines.insert(lines.begin() + 4, "\t# indented comment");
        lines.insert(lines.begin() + 5, "#glyph 65 0 0 1 1 0 0 0"); // no space after the #
        lines[kFontIndex] = "  font\t64  8 1024\t512 1.0 0.2 0.7 0.5  ";
        const CaptureStderr err;
        CHECK(Font::parse(join(lines, "\r\n"), "ui.txt").has_value());
        CHECK(err.str().empty());
    }
    SECTION("the glyph lines may come in any order, and the last line needs no newline") {
        std::vector<std::string> lines = goodLines();
        std::swap(lines[indexOf(65)], lines[indexOf(126)]);
        std::swap(lines[indexOf(32)], lines[indexOf(90)]);
        std::string text = join(lines);
        text.pop_back();
        CHECK(Font::parse(text, "ui.txt").has_value());
    }
    SECTION("a blank glyph has a cell of no size, anywhere in the atlas") {
        const CaptureStderr err;
        std::vector<std::string> lines = goodLines();
        lines[indexOf(32)] = "glyph 32 0 0 0 0 0.0000 0.0000 0.1992";
        CHECK(Font::parse(join(lines), "ui.txt").has_value());
        lines[indexOf(32)] = "glyph 32 1024 512 0 0 0 0 0.2"; // the far corner still holds it
        CHECK(Font::parse(join(lines), "ui.txt").has_value());
        CHECK(err.str().empty());
    }
    SECTION("a cell may touch the atlas' edges") {
        std::vector<std::string> lines = goodLines();
        lines[indexOf(65)] = "glyph 65 1014 502 10 10 0 0 0.5";
        CHECK(Font::parse(join(lines), "ui.txt").has_value());
    }
}

TEST_CASE("Font::parse names the line and the reason of a bad line", "[engine][font]") {
    SECTION("an unknown keyword") {
        CHECK(errorWith(indexOf(65), "glyf 65 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: unknown keyword 'glyf'\n");
    }
    SECTION("the name is the caller's and the line counts blank lines and comments") {
        std::vector<std::string> lines = goodLines();
        lines.insert(lines.begin(), {"", "# one more"});
        lines.emplace_back("kern 65 86 -0.05");
        const CaptureStderr err;
        CHECK_FALSE(Font::parse(join(lines), "assets/fonts/ui.txt").has_value());
        CHECK(err.str() == "assets/fonts/ui.txt:100: unknown keyword 'kern'\n");
    }

    SECTION("a font line with a number missing, or one that is no number") {
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 0.7") ==
              "ui.txt:2: font line needs 8 numbers\n");
        CHECK(errorWith(kFontIndex, "font") == "ui.txt:2: font line needs 8 numbers\n");
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 tall 0.5") ==
              "ui.txt:2: font line needs 8 numbers\n");
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 0.7x 0.5") ==
              "ui.txt:2: font line needs 8 numbers\n");
    }
    SECTION("an infinity or a NaN is no number here, though from_chars reads both") {
        CHECK(errorWith(kFontIndex, "font inf 8 1024 512 1.0 0.2 0.7 0.5") ==
              "ui.txt:2: font line needs 8 numbers\n");
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 nan 0.5") ==
              "ui.txt:2: font line needs 8 numbers\n");
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 10 0 0 inf") ==
              "ui.txt:36: glyph 65 needs 7 numbers after its code\n");
    }
    SECTION("a font line with a ninth token") {
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 0.7 0.5 0.1") ==
              "ui.txt:2: unexpected extra tokens\n");
    }
    SECTION("everything a size is divided by must be above zero") {
        const std::string reason = "ui.txt:2: em, atlas size and cap height must be above zero\n";
        CHECK(errorWith(kFontIndex, "font 0 8 1024 512 1.0 0.2 0.7 0.5") == reason);
        CHECK(errorWith(kFontIndex, "font -64 8 1024 512 1.0 0.2 0.7 0.5") == reason);
        CHECK(errorWith(kFontIndex, "font 64 8 0 512 1.0 0.2 0.7 0.5") == reason);
        CHECK(errorWith(kFontIndex, "font 64 8 1024 0 1.0 0.2 0.7 0.5") == reason);
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 0 0.5") == reason);
        CHECK(errorWith(kFontIndex, "font 64 8 1024 512 1.0 0.2 -0.7 0.5") == reason);
    }
    SECTION("a spread the shader does not use") {
        // ui.frag is given Renderer::kUiAtlasSpread; an atlas built with another spread would
        // draw every letter too bold or too thin, so the file is refused.
        REQUIRE(engine::Renderer::kUiAtlasSpread == 8.0F);
        CHECK(errorWith(kFontIndex, "font 64 6 1024 512 1.0 0.2 0.7 0.5") ==
              "ui.txt:2: spread differs from Renderer::kUiAtlasSpread\n");
        CHECK(errorWith(kFontIndex, "font 64 8.5 1024 512 1.0 0.2 0.7 0.5") ==
              "ui.txt:2: spread differs from Renderer::kUiAtlasSpread\n");
    }
    SECTION("a second font line") {
        std::vector<std::string> lines = goodLines();
        lines.emplace_back(kFontLine);
        CHECK(errorOf(lines) == "ui.txt:98: a second font line\n");
    }

    SECTION("a glyph line before the font line: its cell cannot be converted yet") {
        std::vector<std::string> lines = goodLines();
        std::swap(lines[kFontIndex], lines[indexOf(32)]);
        CHECK(errorOf(lines) == "ui.txt:2: glyph line before the font line\n");
    }
    SECTION("a code that is no whole number") {
        CHECK(errorWith(indexOf(65), "glyph A 0 0 10 10 0 0 0.5") == "ui.txt:36: bad glyph code\n");
        CHECK(errorWith(indexOf(65), "glyph 65.5 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: bad glyph code\n");
        CHECK(errorWith(indexOf(65), "glyph") == "ui.txt:36: bad glyph code\n");
    }
    SECTION("a code outside the printable ASCII range") {
        CHECK(errorWith(indexOf(65), "glyph 31 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: glyph code 31 is outside 32 to 126\n");
        CHECK(errorWith(indexOf(65), "glyph 127 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: glyph code 127 is outside 32 to 126\n");
        CHECK(errorWith(indexOf(65), "glyph -65 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: glyph code -65 is outside 32 to 126\n");
        CHECK(errorWith(indexOf(65), "glyph 233 0 0 10 10 0 0 0.5") ==
              "ui.txt:36: glyph code 233 is outside 32 to 126\n");
    }
    SECTION("the same glyph twice") {
        CHECK(errorWith(indexOf(66), glyphLine(65)) == "ui.txt:37: glyph 65 is given twice\n");
    }
    SECTION("a glyph line with a number missing, or one that is no number") {
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 10 0 0") ==
              "ui.txt:36: glyph 65 needs 7 numbers after its code\n");
        CHECK(errorWith(indexOf(65), "glyph 65") ==
              "ui.txt:36: glyph 65 needs 7 numbers after its code\n");
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 ten 10 0 0 0.5") ==
              "ui.txt:36: glyph 65 needs 7 numbers after its code\n");
    }
    SECTION("a glyph line with a ninth token") {
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 10 0 0 0.5 0.1") ==
              "ui.txt:36: unexpected extra tokens\n");
    }
    SECTION("a cell that leaves the atlas, on any side") {
        const std::string reason = "ui.txt:36: glyph 65 leaves the atlas\n";
        CHECK(errorWith(indexOf(65), "glyph 65 1015 0 10 10 0 0 0.5") == reason); // right
        CHECK(errorWith(indexOf(65), "glyph 65 0 503 10 10 0 0 0.5") == reason);  // top
        CHECK(errorWith(indexOf(65), "glyph 65 -1 0 10 10 0 0 0.5") == reason);   // left
        CHECK(errorWith(indexOf(65), "glyph 65 0 -1 10 10 0 0 0.5") == reason);   // bottom
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 -10 10 0 0 0.5") == reason);   // inside out
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 -10 0 0 0.5") == reason);
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 1025 10 0 0 0.5") == reason); // too wide
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 513 0 0 0.5") == reason);  // too tall
    }
    SECTION("a pen that would move backwards") {
        CHECK(errorWith(indexOf(65), "glyph 65 0 0 10 10 0 0 -0.5") ==
              "ui.txt:36: glyph 65 has a negative advance\n");
    }
    SECTION("only the first bad line is reported, in one line") {
        std::vector<std::string> lines = goodLines();
        lines[indexOf(40)] = "nonsense";
        lines[indexOf(50)] = "more nonsense";
        CHECK(errorOf(lines) == "ui.txt:11: unknown keyword 'nonsense'\n");
    }
}

TEST_CASE("Font::parse refuses a file that ends early, without a line number", "[engine][font]") {
    SECTION("an empty file, or one of comments only, has no font line") {
        CHECK(errorOf({}) == "ui.txt: no font line\n");
        CHECK(errorOf({"# nothing", "", "# here"}) == "ui.txt: no font line\n");
    }
    SECTION("a font line alone has no glyphs: the first missing one is named") {
        CHECK(errorOf({kFontLine}) == "ui.txt: no glyph line for code 32\n");
    }
    SECTION("one glyph missing, wherever it is") {
        for (const int code : {32, 63, 65, 126}) {
            std::vector<std::string> lines = goodLines();
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(indexOf(code)));
            INFO("code " << code);
            CHECK(errorOf(lines) ==
                  "ui.txt: no glyph line for code " + std::to_string(code) + "\n");
        }
    }
    SECTION("a file cut off in the middle names the first glyph it lost") {
        std::vector<std::string> lines = goodLines();
        lines.resize(indexOf(100));
        CHECK(errorOf(lines) == "ui.txt: no glyph line for code 100\n");
    }
}

TEST_CASE("Font::load reads the shipped metrics and reports a file it cannot read",
          "[engine][font][assets]") {
    const std::filesystem::path root = platform::fs::assetRoot();

    SECTION("assets/fonts/ui.txt, as tools/fontgen.py wrote it") {
        // Loading it also proves its spread is the one the renderer gives the shader.
        const CaptureStderr err;
        CHECK(Font::load(root / "fonts/ui.txt").has_value());
        CHECK(err.str().empty());
    }
    SECTION("a missing file: one line with the path and the OS reason") {
        const std::filesystem::path path = root / "fonts/does_not_exist.txt";
        const CaptureStderr err;
        CHECK_FALSE(Font::load(path).has_value());
        const std::string printed = err.str();
        CHECK(printed.starts_with(path.string() + ": cannot read file ("));
        CHECK(printed.ends_with(")\n"));
        CHECK(std::ranges::count(printed, '\n') == 1);
    }
    SECTION("a bad file on disk is named by its path, with the line") {
        const TempDir dir;
        const std::filesystem::path path = dir.path() / "broken.txt";
        {
            std::ofstream out(path, std::ios::binary);
            out << "# header\n" << kFontLine << "\nglyph 65 0 0 2000 10 0 0 0.5\n";
        }
        const CaptureStderr err;
        CHECK_FALSE(Font::load(path).has_value());
        CHECK(err.str() == path.string() + ":3: glyph 65 leaves the atlas\n");
    }
}

// ------------------------------------------------------------------ the pen: width and draw
namespace {

// The interface pass's uniforms that tell one quad from another. The shared fake GL does not
// know ui.vert / ui.frag's names, so they get locations here, far from its own.
constexpr GLint kLocRect = 100;
constexpr GLint kLocFillLeft = 101;
constexpr GLint kLocFillRight = 102;
constexpr GLint kLocBorder = 103;
constexpr GLint kLocCell = 104;
constexpr GLint kLocSource = 105;
constexpr GLint kLocWeight = 106;
constexpr GLint kLocBorderWidth = 107;

// One quad as the shader would get it: the values current at its DrawElements.
struct Drawn {
    std::array<float, 4> rect{};      // origin x, y, then width, height
    std::array<float, 4> fill{};      // uFillLeft
    std::array<float, 4> fillRight{}; // uFillRight
    std::array<float, 4> border{};    // uBorder
    std::array<float, 4> cell{};      // uCell
    int source{-1};                   // uSource
    float weight{-1.0F};              // uWeight, atlas texels
    float borderWidth{-1.0F};         // uBorderWidth
};

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
Drawn current;            // what the uniforms hold now
std::vector<Drawn> quads; // one entry per DrawElements, in draw order
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

GLint APIENTRY uiGetUniformLocation(GLuint program, const GLchar* name) {
    constexpr std::array<std::pair<const char*, GLint>, 8> kNames{{
        {"uRect", kLocRect},
        {"uFillLeft", kLocFillLeft},
        {"uFillRight", kLocFillRight},
        {"uBorder", kLocBorder},
        {"uCell", kLocCell},
        {"uSource", kLocSource},
        {"uWeight", kLocWeight},
        {"uBorderWidth", kLocBorderWidth},
    }};
    for (const auto& [uniform, location] : kNames) {
        if (std::strcmp(uniform, name) == 0) {
            return location;
        }
    }
    return fakegl::fakeGetUniformLocation(program, name);
}
void APIENTRY uiUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    const std::array<float, 4> v{value[0], value[1], value[2], value[3]};
    if (location == kLocRect) {
        current.rect = v;
    } else if (location == kLocFillLeft) {
        current.fill = v;
    } else if (location == kLocFillRight) {
        current.fillRight = v;
    } else if (location == kLocBorder) {
        current.border = v;
    } else if (location == kLocCell) {
        current.cell = v;
    } else {
        fakegl::fakeUniform4fv(location, count, value);
    }
}
void APIENTRY uiUniform1i(GLint location, GLint v0) {
    if (location == kLocSource) {
        current.source = v0;
    } else {
        fakegl::fakeUniform1i(location, v0);
    }
}
void APIENTRY uiUniform1f(GLint location, GLfloat v0) {
    if (location == kLocWeight) {
        current.weight = v0;
    } else if (location == kLocBorderWidth) {
        current.borderWidth = v0;
    } else {
        fakegl::fakeUniform1f(location, v0);
    }
}
void APIENTRY uiDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    quads.push_back(current);
    fakegl::fakeDrawElements(mode, count, type, indices);
}

// The shared fake GL with the five entries above on top; the recording starts empty.
void installUiGl() {
    fakegl::install();
    gl::GetUniformLocation = &uiGetUniformLocation;
    gl::Uniform4fv = &uiUniform4fv;
    gl::Uniform1i = &uiUniform1i;
    gl::Uniform1f = &uiUniform1f;
    gl::DrawElements = &uiDrawElements;
    current = Drawn{};
    quads.clear();
}

engine::Renderer makeRenderer() {
    std::optional<engine::Renderer> renderer = engine::Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort(); // no value_or for a move-only type; see test_renderer
    }
    return std::move(*renderer);
}

Font parsed(const std::vector<std::string>& lines) {
    std::optional<Font> font = Font::parse(join(lines), "ui.txt");
    if (!font) {
        std::abort();
    }
    return *font;
}

// assets/fonts/ui.txt, as tools/fontgen.py wrote it. Aborts when it does not load: Font::load
// has a test of its own above, and an abort keeps the optional's access checked for clang-tidy.
Font shippedFont() {
    std::optional<Font> font =
        Font::load(std::filesystem::path(platform::fs::assetRoot()) / "fonts/ui.txt");
    if (!font) {
        std::abort();
    }
    return *font;
}

// A font with round numbers. 64 texels per em and capitals 0.5 em high, so text asked for with
// capitals 5 units high has an em of 10 canvas units and a texel of 10 / 64. Three glyphs with
// metrics of their own; the rest keep goodLines()' 10 x 10 cell and an advance of half an em.
//   space: no cell, advance 0.25 em
//   A: cell 320 0 32 48, corner (-0.125, -0.25) em from the pen, advance 0.5 em
//   g: cell 400 128 16 64, corner (-0.0625, -0.5) em, advance 0.375 em
//   ?: cell 640 256 64 32, corner (0, 0), advance 0.75 em
Font roundFont() {
    std::vector<std::string> lines = goodLines();
    lines[kFontIndex] = "font 64 8 1024 512 1.0 0.25 0.5 0.4";
    lines[indexOf(' ')] = "glyph 32 0 0 0 0 0 0 0.25";
    lines[indexOf('A')] = "glyph 65 320 0 32 48 -0.125 -0.25 0.5";
    lines[indexOf('g')] = "glyph 103 400 128 16 64 -0.0625 -0.5 0.375";
    lines[indexOf('?')] = "glyph 63 640 256 64 32 0 0 0.75";
    return parsed(lines);
}

constexpr float kCap = 5.0F; // capitals this high make roundFont()'s em 10 canvas units
constexpr std::array<float, 4> kCellA{320.0F / 1024.0F, 0.0F, 32.0F / 1024.0F, 48.0F / 512.0F};
constexpr std::array<float, 4> kCellG{400.0F / 1024.0F, 128.0F / 512.0F, 16.0F / 1024.0F,
                                      64.0F / 512.0F};
constexpr std::array<float, 4> kCellQuestion{640.0F / 1024.0F, 256.0F / 512.0F, 64.0F / 1024.0F,
                                             32.0F / 512.0F};
const math::Vec4 kCream = math::Vec4(1.0F, 0.96F, 0.87F, 1.0F);

// One frame with `text` drawn into it; returns the quads the renderer drew for it.
std::vector<Drawn> drawn(engine::Renderer& renderer, const Font& font, std::string_view text,
                         math::Vec2 anchor, float capHeight, Font::Align align = Font::Align::Left,
                         float weight = 0.0F) {
    quads.clear();
    renderer.beginFrame(1600, 900, engine::Camera{});
    font.draw(renderer, text, anchor, capHeight, kCream, align, weight);
    (void)renderer.endFrame();
    return quads;
}

void checkRect(const Drawn& quad, float x, float y, float w, float h) {
    const std::array<float, 4> expected{x, y, w, h};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        INFO("rect[" << i << "]");
        CHECK_THAT(quad.rect[i],
                   Catch::Matchers::WithinAbs(static_cast<double>(expected[i]), 1e-4));
    }
}

} // namespace

TEST_CASE("Font::width adds up the advances, in canvas units", "[engine][font]") {
    const Font font = roundFont();

    SECTION("an em is the cap height asked for over the font's own") {
        // Capitals 5 units high in a font whose capitals are 0.5 em: an em of 10 units.
        CHECK_THAT(font.width("A", kCap), Catch::Matchers::WithinAbs(5.0, 1e-5));  // 0.5 em
        CHECK_THAT(font.width("g", kCap), Catch::Matchers::WithinAbs(3.75, 1e-5)); // 0.375 em
        CHECK_THAT(font.width(" ", kCap), Catch::Matchers::WithinAbs(2.5, 1e-5));  // 0.25 em
        CHECK_THAT(font.width("A g", kCap), Catch::Matchers::WithinAbs(11.25, 1e-5));
    }
    SECTION("the empty string is 0 wide") {
        CHECK(font.width("", kCap) == 0.0F);
    }
    SECTION("the width scales with the size and with nothing else") {
        CHECK_THAT(font.width("A g", 2.0F * kCap), Catch::Matchers::WithinAbs(22.5, 1e-5));
        CHECK_THAT(font.width("A g", 0.2F * kCap), Catch::Matchers::WithinAbs(2.25, 1e-5));
    }
    SECTION("the cell's size and the margin around the glyph do not count: only the advance") {
        // 'g' has the tallest and narrowest cell and '?' the widest; neither changes the sum.
        CHECK_THAT(font.width("gg", kCap), Catch::Matchers::WithinAbs(7.5, 1e-5));
        CHECK_THAT(font.width("??", kCap), Catch::Matchers::WithinAbs(15.0, 1e-5));
    }
    SECTION("a character outside ASCII 32 to 126 is as wide as '?'") {
        const float question = font.width("?", kCap);
        CHECK(font.width("\n", kCap) == question);
        CHECK(font.width("\x7f", kCap) == question);
        CHECK(font.width("\x1f", kCap) == question);
        CHECK(font.width("\xff", kCap) == question);
        // "é" in UTF-8 is two bytes above 127: two question marks. `char` is signed on most
        // compilers, so both are negative as a `char` and must not index before the table.
        CHECK(font.width("\xc3\xa9", kCap) == 2.0F * question);
        // The first and the last of the table are themselves.
        CHECK(font.width(" ", kCap) != question);
        CHECK(font.width("~", kCap) == font.width("}", kCap)); // 0.5 em each, not '?'
    }
}

TEST_CASE("Font::draw queues one glyph quad per inked character along the baseline",
          "[engine][font][assets]") {
    installUiGl();
    engine::Renderer renderer = makeRenderer();
    const Font font = roundFont();
    const math::Vec2 anchor = math::Vec2(20.0F, 50.0F);

    SECTION("a glyph's quad: its cell, scaled by the em, hung from the pen by its offset") {
        const std::vector<Drawn> out = drawn(renderer, font, "A", anchor, kCap);
        REQUIRE(out.size() == 1);
        // The corner is (-0.125, -0.25) em from the pen: left of it and under the baseline,
        // where the atlas' margin around the glyph goes. 32 x 48 texels are 0.5 x 0.75 em.
        checkRect(out[0], 20.0F - 1.25F, 50.0F - 2.5F, 5.0F, 7.5F);
        CHECK(out[0].cell == kCellA);
        CHECK(out[0].source == static_cast<int>(engine::UiSource::Glyph));
    }
    SECTION("the colour fills the whole letter: no gradient, no outline") {
        const std::vector<Drawn> out = drawn(renderer, font, "A", anchor, kCap);
        REQUIRE(out.size() == 1);
        const std::array<float, 4> cream{kCream.x, kCream.y, kCream.z, kCream.w};
        CHECK(out[0].fill == cream);
        CHECK(out[0].fillRight == cream);
        CHECK(out[0].borderWidth == 0.0F);
        CHECK(out[0].border == std::array<float, 4>{0.0F, 0.0F, 0.0F, 0.0F});
    }
    SECTION("the pen moves by each advance: a space draws nothing and still moves it") {
        const std::vector<Drawn> out = drawn(renderer, font, "A gA", anchor, kCap);
        REQUIRE(out.size() == 3); // four characters, three with ink
        CHECK(out[0].cell == kCellA);
        CHECK(out[1].cell == kCellG);
        CHECK(out[2].cell == kCellA);
        // Pens at 20, then 25 after A, 27.5 after the space, 31.25 after g.
        checkRect(out[0], 20.0F - 1.25F, 47.5F, 5.0F, 7.5F);
        checkRect(out[1], 27.5F - 0.625F, 50.0F - 5.0F, 2.5F, 10.0F); // g hangs below the line
        checkRect(out[2], 31.25F - 1.25F, 47.5F, 5.0F, 7.5F);
        CHECK(renderer.lastFrameStats().uiQuads == 3);
    }
    SECTION("the baseline is the anchor's y for every glyph, whatever its own offset") {
        const std::vector<Drawn> low = drawn(renderer, font, "Ag", math::Vec2(0.0F, 10.0F), kCap);
        const std::vector<Drawn> high = drawn(renderer, font, "Ag", math::Vec2(0.0F, 70.0F), kCap);
        REQUIRE(low.size() == 2);
        REQUIRE(high.size() == 2);
        for (std::size_t i = 0; i < 2; ++i) {
            CHECK_THAT(high[i].rect[1] - low[i].rect[1], Catch::Matchers::WithinAbs(60.0, 1e-4));
            CHECK(high[i].rect[0] == low[i].rect[0]);
        }
    }
    SECTION("the size scales the quads and the steps between them alike") {
        const std::vector<Drawn> out = drawn(renderer, font, "AA", anchor, 2.0F * kCap);
        REQUIRE(out.size() == 2);
        checkRect(out[0], 20.0F - 2.5F, 50.0F - 5.0F, 10.0F, 15.0F);
        checkRect(out[1], 30.0F - 2.5F, 50.0F - 5.0F, 10.0F, 15.0F);
        CHECK(out[0].cell == kCellA); // the cell is the atlas': the size does not touch it
    }
    SECTION("the empty string, and one of spaces only, queue nothing") {
        CHECK(drawn(renderer, font, "", anchor, kCap).empty());
        CHECK(drawn(renderer, font, "   ", anchor, kCap).empty());
        CHECK(renderer.lastFrameStats().uiQuads == 0);
    }
    SECTION("a character outside ASCII 32 to 126 draws as '?', and none reads off the table") {
        const std::vector<Drawn> out = drawn(renderer, font, "A\n\x7f\xc3\xa9", anchor, kCap);
        REQUIRE(out.size() == 5); // A, then four question marks: é is two bytes
        CHECK(out[0].cell == kCellA);
        for (std::size_t i = 1; i < out.size(); ++i) {
            INFO("quad " << i);
            CHECK(out[i].cell == kCellQuestion);
            // '?' sits on the pen with no offset; pens at 25, 32.5, 40, 47.5.
            checkRect(out[i], 25.0F + (7.5F * static_cast<float>(i - 1)), 50.0F, 10.0F, 5.0F);
        }
    }
}

TEST_CASE("Font::draw aligns a line against its anchor by the width it measures",
          "[engine][font][assets]") {
    installUiGl();
    engine::Renderer renderer = makeRenderer();
    const Font font = roundFont();
    const math::Vec2 anchor = math::Vec2(80.0F, 30.0F);
    const std::string text = "Ag A";
    const float wide = font.width(text, kCap);
    REQUIRE_THAT(wide, Catch::Matchers::WithinAbs(16.25, 1e-5)); // 5 + 3.75 + 2.5 + 5

    // Where the pen stood for the first glyph: its quad's corner, less the glyph's own offset.
    const auto start = [&](Font::Align align) {
        const std::vector<Drawn> out = drawn(renderer, font, text, anchor, kCap, align);
        REQUIRE(out.size() == 3);
        return out.front().rect[0] + 1.25F;
    };

    SECTION("left: the pen starts on the anchor") {
        CHECK_THAT(start(Font::Align::Left), Catch::Matchers::WithinAbs(80.0, 1e-4));
    }
    SECTION("the default is left") {
        const std::vector<Drawn> out = drawn(renderer, font, text, anchor, kCap);
        REQUIRE(out.size() == 3);
        CHECK_THAT(out.front().rect[0], Catch::Matchers::WithinAbs(78.75, 1e-4));
    }
    SECTION("right: the pen ends on the anchor") {
        CHECK_THAT(start(Font::Align::Right), Catch::Matchers::WithinAbs(80.0 - 16.25, 1e-4));
    }
    SECTION("centre: half the width to each side") {
        CHECK_THAT(start(Font::Align::Center), Catch::Matchers::WithinAbs(80.0 - 8.125, 1e-4));
    }
    SECTION("a measured width is the drawn one: the last pen stops a width from the first") {
        // The plan's check for this step. The last glyph is an A: its quad's corner plus its
        // offset is the pen before it, and its advance takes the pen to the line's end.
        for (const Font::Align align :
             {Font::Align::Left, Font::Align::Center, Font::Align::Right}) {
            const std::vector<Drawn> out = drawn(renderer, font, text, anchor, kCap, align);
            REQUIRE(out.size() == 3);
            const float first = out.front().rect[0] + 1.25F;
            const float end = out.back().rect[0] + 1.25F + 5.0F;
            CHECK_THAT(end - first, Catch::Matchers::WithinAbs(static_cast<double>(wide), 1e-4));
        }
    }
    SECTION("alignment moves the line along x only") {
        const std::vector<Drawn> left = drawn(renderer, font, text, anchor, kCap);
        const std::vector<Drawn> right =
            drawn(renderer, font, text, anchor, kCap, Font::Align::Right);
        REQUIRE(left.size() == right.size());
        for (std::size_t i = 0; i < left.size(); ++i) {
            CHECK(left[i].rect[1] == right[i].rect[1]);
            CHECK(left[i].rect[2] == right[i].rect[2]);
            CHECK(left[i].rect[3] == right[i].rect[3]);
            CHECK(left[i].cell == right[i].cell);
            CHECK_THAT(left[i].rect[0] - right[i].rect[0],
                       Catch::Matchers::WithinAbs(static_cast<double>(wide), 1e-4));
        }
    }
}

TEST_CASE("Font::draw gives the weight in atlas texels and allocates nothing",
          "[engine][font][assets]") {
    installUiGl();
    engine::Renderer renderer = makeRenderer();
    const Font font = roundFont();
    const math::Vec2 anchor = math::Vec2(10.0F, 10.0F);

    SECTION("no weight asked for: the font as it is") {
        const std::vector<Drawn> out = drawn(renderer, font, "A", anchor, kCap);
        REQUIRE(out.size() == 1);
        CHECK(out[0].weight == 0.0F);
    }
    SECTION("the caller thinks in em, the shader in texels: 64 of them to the em here") {
        const std::vector<Drawn> bold =
            drawn(renderer, font, "Ag", anchor, kCap, Font::Align::Left, 0.02F);
        REQUIRE(bold.size() == 2);
        CHECK_THAT(bold[0].weight, Catch::Matchers::WithinAbs(1.28, 1e-5));
        CHECK_THAT(bold[1].weight, Catch::Matchers::WithinAbs(1.28, 1e-5));
        const std::vector<Drawn> thin =
            drawn(renderer, font, "A", anchor, kCap, Font::Align::Left, -0.015F);
        REQUIRE(thin.size() == 1);
        CHECK_THAT(thin[0].weight, Catch::Matchers::WithinAbs(-0.96, 1e-5));
    }
    SECTION("the weight does not depend on the text's size: it is a share of the em") {
        const std::vector<Drawn> modest =
            drawn(renderer, font, "A", anchor, kCap, Font::Align::Left, 0.02F);
        const std::vector<Drawn> huge =
            drawn(renderer, font, "A", anchor, 8.0F * kCap, Font::Align::Left, 0.02F);
        REQUIRE(modest.size() == 1);
        REQUIRE(huge.size() == 1);
        CHECK(modest[0].weight == huge[0].weight);
    }
    SECTION("measuring and drawing a line allocate nothing") {
        const std::string_view text = "PERSONAL BEST 1,782 m ?!";
        renderer.beginFrame(1600, 900, engine::Camera{});
        const std::size_t before = g_allocations;
        const float wide = font.width(text, kCap);
        font.draw(renderer, text, anchor, kCap, kCream, Font::Align::Center, 0.01F);
        font.draw(renderer, text, anchor, kCap, kCream, Font::Align::Right);
        CHECK(g_allocations == before);
        CHECK(wide > 0.0F);
        quads.reserve(64); // the recording below may allocate; the font did not
        (void)renderer.endFrame();
    }
}

TEST_CASE("The shipped font measures and draws the mockups' strings", "[engine][font][assets]") {
    installUiGl();
    engine::Renderer renderer = makeRenderer();
    const Font font = shippedFont();

    SECTION("widths, from the advances tools/fontgen.py wrote") {
        // Worked out from ui.txt by a script: the sum of the advances times 16 / 0.7012.
        CHECK_THAT(font.width("42RUN", 16.0F), Catch::Matchers::WithinAbs(53.212, 2e-3));
        CHECK_THAT(font.width("PERSONAL BEST", 2.0F), Catch::Matchers::WithinAbs(16.010, 2e-3));
        CHECK_THAT(font.width("1,782 m", 5.0F), Catch::Matchers::WithinAbs(18.453, 2e-3));
        CHECK_THAT(font.width("Start run", 2.4F), Catch::Matchers::WithinAbs(10.716, 2e-3));
    }
    SECTION("\"Hi\" with capitals 16 units high, from (10, 50)") {
        const std::vector<Drawn> out = drawn(renderer, font, "Hi", math::Vec2(10.0F, 50.0F), 16.0F);
        REQUIRE(out.size() == 2);
        // The cells carry eight texels of margin, 2.85 units at this size: both corners sit
        // that far left of their pen and under the baseline.
        CHECK_THAT(out[0].rect[0], Catch::Matchers::WithinAbs(7.148, 2e-3));
        CHECK_THAT(out[0].rect[1], Catch::Matchers::WithinAbs(47.148, 2e-3));
        CHECK_THAT(out[0].rect[2], Catch::Matchers::WithinAbs(16.757, 2e-3));
        CHECK_THAT(out[0].rect[3], Catch::Matchers::WithinAbs(21.748, 2e-3));
        CHECK_THAT(out[1].rect[0], Catch::Matchers::WithinAbs(18.023, 2e-3));
        CHECK_THAT(out[1].rect[2], Catch::Matchers::WithinAbs(10.696, 2e-3));
        CHECK_THAT(font.width("Hi", 16.0F), Catch::Matchers::WithinAbs(15.776, 2e-3));
    }
    SECTION("every cell lies inside the atlas, and a capital is the height asked for") {
        // The quad of 'H' is its cell: 16 texels of margin taller than the capital itself.
        const std::vector<Drawn> out = drawn(renderer, font, "H", math::Vec2(0.0F, 0.0F), 7.012F);
        REQUIRE(out.size() == 1);
        const float em = 10.0F;                 // 7.012 / 0.7012
        const float margin = em * 8.0F / 64.0F; // the spread, in canvas units
        CHECK_THAT(out[0].rect[3] - (2.0F * margin), Catch::Matchers::WithinAbs(7.012, 0.16));
        for (const float edge : {out[0].cell[0], out[0].cell[1], out[0].cell[0] + out[0].cell[2],
                                 out[0].cell[1] + out[0].cell[3]}) {
            CHECK(edge >= 0.0F);
            CHECK(edge <= 1.0F);
        }
    }
    SECTION("all 95 characters draw, each from a cell of its own, but the space") {
        std::string all;
        for (int code = kFirst; code <= kLast; ++code) {
            all.push_back(static_cast<char>(code));
        }
        const std::vector<Drawn> out = drawn(renderer, font, all, math::Vec2(0.0F, 50.0F), 1.0F);
        REQUIRE(out.size() == 94);
        for (std::size_t i = 0; i < out.size(); ++i) {
            for (std::size_t j = i + 1; j < out.size(); ++j) {
                REQUIRE(out[i].cell != out[j].cell);
            }
            CHECK(out[i].source == 1);
        }
    }
}
