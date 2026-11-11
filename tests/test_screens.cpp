// M4.7: game::screens - the menu, pause and game-over texts. The strings and rows are data in the
// header, so the first cases check them without a renderer; the draw cases count glyphs and read
// their rows off the fake GL's model matrices.

#include "engine/camera.hpp"
#include "engine/math/mat4.hpp"
#include "engine/renderer.hpp"
#include "game/hud.hpp"
#include "game/screens.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using fakegl::g;
using game::Hud;
namespace screens = game::screens;

namespace {

constexpr std::array<std::string_view, 10> kEveryText{
    screens::kTitle,        screens::kStartPrompt, screens::kQuitPrompt, screens::kPaused,
    screens::kResumePrompt, screens::kMenuPrompt,  screens::kGameOver,   screens::kRetryPrompt,
    screens::kNewBest,      screens::kBestLabel,
};

// How many characters of `text` Hud::drawText has a mesh for: capitals and digits.
constexpr int glyphs(std::string_view text) {
    int count = 0;
    for (const char c : text) {
        count += (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? 1 : 0;
    }
    return count;
}

// True when `text` is only what drawText draws or skips on purpose: capitals, digits, spaces.
constexpr bool drawable(std::string_view text) {
    return glyphs(text) + static_cast<int>(std::ranges::count(text, ' ')) ==
           static_cast<int>(text.size());
}

engine::Renderer makeRenderer() {
    std::optional<engine::Renderer> renderer = engine::Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

Hud makeHud() {
    std::optional<Hud> hud = Hud::load(platform::fs::assetRoot());
    if (!hud) {
        std::abort();
    }
    return std::move(*hud);
}

// What one HUD-only frame submitted.
struct Drawn {
    int glyphs{0};              // FrameStats::hudElements
    std::size_t allocations{0}; // heap allocations inside the draw call itself
};

// One HUD-only frame at `width` x `height`; leaves the glyphs' model matrices in
// g.modelMatrices. The fake GL's own recording allocates, so only `draw` is measured.
template <typename Draw>
Drawn frame(engine::Renderer& renderer, int width, int height, Draw draw) {
    g.modelMatrices.clear();
    renderer.beginFrame(width, height, engine::Camera{});
    const std::size_t before = g_allocations;
    draw();
    const std::size_t allocations = g_allocations - before;
    return Drawn{.glyphs = renderer.endFrame().hudElements, .allocations = allocations};
}

// The distinct rows of the glyphs drawn last: bottom edge (the matrix's y translation) plus
// half the glyph height (its y scale), rounded to a tenth of a canvas unit.
std::set<int> rowsDrawn() {
    std::set<int> rows;
    for (const math::Mat4& m : g.modelMatrices) {
        rows.insert(static_cast<int>(std::lround((m.m[13] + (0.5F * m.m[5])) * 10.0F)));
    }
    return rows;
}

int tenths(float row) {
    return static_cast<int>(std::lround(row * 10.0F));
}

} // namespace

// ------------------------------------------------------------------ the data
TEST_CASE("Screen texts are capitals, digits and spaces that fit a line", "[game][screens]") {
    for (const std::string_view text : kEveryText) {
        INFO(text);
        CHECK(drawable(text));
        CHECK(text.size() <= Hud::kMaxTextLength);
        CHECK(glyphs(text) > 0);
    }
    STATIC_CHECK(screens::kTitle == "42RUN");
}

TEST_CASE("Screen lines fit a square window and do not overlap", "[game][screens]") {
    // The canvas is 100 units high and 100 * aspect wide: a square window is the narrowest
    // the game is expected in. The longest line of each height must fit it with a margin.
    constexpr float kSquare = engine::Renderer::kHudHeight;
    constexpr float kSide = 4.0F;
    CHECK(Hud::textWidth(screens::kTitle.size(), screens::kTitleHeight) < kSquare - kSide);
    CHECK(Hud::textWidth(screens::kGameOver.size(), screens::kHeadingHeight) < kSquare - kSide);
    CHECK(Hud::textWidth(screens::kPaused.size(), screens::kHeadingHeight) < kSquare - kSide);
    CHECK(Hud::textWidth(std::string_view("999999999 M").size(), screens::kValueHeight) <
          kSquare - kSide);
    CHECK(Hud::textWidth(std::string_view("BEST 999999999 M").size(), screens::kLineHeight) <
          kSquare - kSide);
    for (const std::string_view prompt :
         {screens::kStartPrompt, screens::kQuitPrompt, screens::kResumePrompt, screens::kMenuPrompt,
          screens::kRetryPrompt}) {
        INFO(prompt);
        CHECK(Hud::textWidth(prompt.size(), screens::kPromptHeight) < kSquare - kSide);
    }

    // Rows from the top down, each clear of the next by half of both glyph heights.
    STATIC_CHECK(screens::kHeadingRow - (0.5F * screens::kTitleHeight) >
                 screens::kValueRow + (0.5F * screens::kValueHeight));
    STATIC_CHECK(screens::kValueRow - (0.5F * screens::kValueHeight) >
                 screens::kBestRow + (0.5F * screens::kLineHeight));
    STATIC_CHECK(screens::kBestRow - (0.5F * screens::kLineHeight) >
                 screens::kPromptRow + (0.5F * screens::kPromptHeight));
    STATIC_CHECK(screens::kPromptRow - (0.5F * screens::kPromptHeight) >
                 screens::kBackRow + (0.5F * screens::kPromptHeight));
    STATIC_CHECK(screens::kBackRow - (0.5F * screens::kPromptHeight) > 0.0F);
    STATIC_CHECK(screens::kHeadingRow + (0.5F * screens::kTitleHeight) <
                 engine::Renderer::kHudHeight);
    // The meter keeps the top-right corner: the heading stays under its two rows.
    STATIC_CHECK(screens::kHeadingRow + (0.5F * screens::kTitleHeight) <
                 engine::Renderer::kHudHeight - Hud::kMargin - (2.0F * Hud::kGlyphHeight) -
                     Hud::kRowGap);
}

// ------------------------------------------------------------------ metersLine
TEST_CASE("screens::metersLine writes '<label> <meters> M' without allocating", "[game][screens]") {
    std::array<char, Hud::kMaxTextLength> buffer{};

    CHECK(screens::metersLine(buffer, "BEST", 1234) == "BEST 1234 M");
    CHECK(screens::metersLine(buffer, "BEST", 0) == "BEST 0 M");
    CHECK(screens::metersLine(buffer, {}, 480) == "480 M"); // no label, no leading space
    CHECK(screens::metersLine(buffer, {}, 0) == "0 M");

    SECTION("the number is clamped to what the HUD shows") {
        CHECK(screens::metersLine(buffer, "BEST", -7) == "BEST 0 M");
        CHECK(screens::metersLine(buffer, "BEST", 999'999'999) == "BEST 999999999 M");
        CHECK(screens::metersLine(buffer, "BEST", 2'147'483'647) == "BEST 999999999 M");
    }
    SECTION("a label too long keeps the number and loses its own tail") {
        const std::string_view line =
            screens::metersLine(buffer, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 999'999'999);
        CHECK(line.size() == Hud::kMaxTextLength);
        CHECK(line == "ABCDEFGHIJKL 999999999 M");
        CHECK(screens::metersLine(buffer, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 5) == "ABCDEFGHIJKL 5 M");
    }
    SECTION("the result points into the buffer and every result is drawable") {
        const std::string_view line = screens::metersLine(buffer, "BEST", 42);
        CHECK(line.data() == buffer.data());
        CHECK(drawable(line));
    }
    SECTION("never allocates") {
        const std::size_t before = g_allocations;
        const std::string_view line = screens::metersLine(buffer, screens::kBestLabel, 123456);
        CHECK(g_allocations == before);
        CHECK(line == "BEST 123456 M");
    }
}

// ------------------------------------------------------------------ drawing
TEST_CASE("screens::drawMenu: title, best when there is one, the two prompts",
          "[game][screens][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    const Hud hud = makeHud();
    const int fixed =
        glyphs(screens::kTitle) + glyphs(screens::kStartPrompt) + glyphs(screens::kQuitPrompt);

    SECTION("no best yet: no best line") {
        const Drawn drawn =
            frame(renderer, 1280, 720, [&] { screens::drawMenu(renderer, hud, 0); });
        CHECK(drawn.glyphs == fixed);
        CHECK(drawn.allocations == 0);
        CHECK(rowsDrawn() == std::set<int>{tenths(screens::kHeadingRow),
                                           tenths(screens::kPromptRow), tenths(screens::kBackRow)});
    }
    SECTION("with a best: 'BEST 1234 M' between the title and the prompts") {
        const Drawn drawn =
            frame(renderer, 1280, 720, [&] { screens::drawMenu(renderer, hud, 1234); });
        CHECK(drawn.glyphs == fixed + glyphs("BEST 1234 M"));
        CHECK(drawn.allocations == 0);
        CHECK(rowsDrawn() == std::set<int>{tenths(screens::kHeadingRow), tenths(screens::kBestRow),
                                           tenths(screens::kPromptRow), tenths(screens::kBackRow)});
    }
    SECTION("every glyph is on the canvas, in a square window too") {
        for (const int width : {1280, 720}) {
            (void)frame(renderer, width, 720,
                        [&] { screens::drawMenu(renderer, hud, 999'999'999); });
            const float canvas = renderer.hudWidth();
            for (const math::Mat4& m : g.modelMatrices) {
                CHECK(m.m[12] >= 0.0F);
                CHECK(m.m[12] + (Hud::kGlyphCellWidth * m.m[0]) <= canvas);
                CHECK(m.m[13] >= 0.0F);
                CHECK(m.m[13] + m.m[5] <= engine::Renderer::kHudHeight);
            }
        }
    }
}

TEST_CASE("screens::drawPause: the heading and the two prompts", "[game][screens][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    const Hud hud = makeHud();
    const Drawn drawn = frame(renderer, 1280, 720, [&] { screens::drawPause(renderer, hud); });
    CHECK(drawn.allocations == 0);
    CHECK(drawn.glyphs ==
          glyphs(screens::kPaused) + glyphs(screens::kResumePrompt) + glyphs(screens::kMenuPrompt));
    CHECK(rowsDrawn() == std::set<int>{tenths(screens::kHeadingRow), tenths(screens::kPromptRow),
                                       tenths(screens::kBackRow)});
}

TEST_CASE("screens::drawGameOver: the distance, then the best or NEW BEST",
          "[game][screens][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    const Hud hud = makeHud();
    const int fixed =
        glyphs(screens::kGameOver) + glyphs(screens::kRetryPrompt) + glyphs(screens::kMenuPrompt);
    const std::set<int> rows{tenths(screens::kHeadingRow), tenths(screens::kValueRow),
                             tenths(screens::kBestRow), tenths(screens::kPromptRow),
                             tenths(screens::kBackRow)};

    SECTION("an ordinary run shows its distance and the best to beat") {
        const Drawn drawn = frame(renderer, 1280, 720,
                                  [&] { screens::drawGameOver(renderer, hud, 480, 1234, false); });
        CHECK(drawn.allocations == 0);
        CHECK(drawn.glyphs == fixed + glyphs("480 M") + glyphs("BEST 1234 M"));
        CHECK(rowsDrawn() == rows);
    }
    SECTION("a record shows NEW BEST in place of the best line") {
        const Drawn drawn = frame(renderer, 1280, 720,
                                  [&] { screens::drawGameOver(renderer, hud, 1500, 1500, true); });
        CHECK(drawn.glyphs == fixed + glyphs("1500 M") + glyphs(screens::kNewBest));
        CHECK(rowsDrawn() == rows);
    }
    SECTION("the widest numbers still fit a square window") {
        (void)frame(renderer, 720, 720,
                    [&] { screens::drawGameOver(renderer, hud, 999'999'999, 999'999'999, false); });
        for (const math::Mat4& m : g.modelMatrices) {
            CHECK(m.m[12] >= 0.0F);
            CHECK(m.m[12] + (Hud::kGlyphCellWidth * m.m[0]) <= renderer.hudWidth());
        }
    }
}
