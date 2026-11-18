// M4.17c: game::screens - the menu, the pause and the game over as a panel of interface quads
// and text. The numbers' text and the grid are checked without a renderer. The draw cases read
// every quad of a frame back from the uniforms the renderer uploads (support/ui_capture.hpp) and
// turn the glyph quads back into the text they spell, with the shipped font.
// M4.17d: the run hud, a plate in the top-right corner after docs/ui_hud.png. It is laid out from
// its right edge to the left, with every digit in a cell of one width.

#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/font.hpp"
#include "engine/render/renderer.hpp"
#include "game/view/screens.hpp"
#include "support/alloc_counter.hpp"
#include "support/assets.hpp"
#include "support/ui_capture.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using engine::Font;
using engine::Renderer;
using uicapture::Quad;
namespace screens = game::screens;

namespace {

constexpr std::array<std::string_view, 18> kEveryWord{
    screens::kTitleLead,  screens::kTitleTail, screens::kEdition,       screens::kPaused,
    screens::kGameOver,   screens::kBestLabel, screens::kDistanceLabel, screens::kCoinsLabel,
    screens::kBestPrefix, screens::kNewBest,   screens::kStart,         screens::kResume,
    screens::kRetry,      screens::kQuit,      screens::kConfirmKey,    screens::kBackKey,
    screens::kMeterUnit,  screens::kSpeaker,
};

std::array<float, 4> asArray(math::Vec4 v) {
    return {v.x, v.y, v.z, v.w};
}

// One frame at `width` x `height` pixels with `draw` in it; returns its quads in submit order.
std::vector<Quad> frame(Renderer& renderer, const std::function<void(Renderer&)>& draw,
                        int width = 1600, int height = 900) {
    uicapture::quads.clear();
    renderer.beginFrame(width, height, engine::Camera{});
    draw(renderer);
    (void)renderer.endFrame();
    return uicapture::quads;
}

// Which character each atlas cell is, found by drawing every character once.
std::map<std::array<float, 4>, char> cellsOf(Renderer& renderer, const Font& font) {
    std::map<std::array<float, 4>, char> cells;
    for (char c = '!'; c <= '~'; ++c) {
        const std::vector<Quad> one = frame(renderer, [&](Renderer& r) {
            font.draw(r, std::string_view(&c, 1), math::Vec2(10.0F, 10.0F), 2.0F, screens::kCream);
        });
        REQUIRE(one.size() == 1);
        cells[one.front().cell] = c;
    }
    REQUIRE(cells.size() == 94);
    return cells;
}

// The glyph quads of `quads` as the text they spell, in submit order. Spaces draw nothing, so
// the words run together: "Start run" reads "Startrun".
std::string spelled(const std::vector<Quad>& quads,
                    const std::map<std::array<float, 4>, char>& cells) {
    std::string text;
    for (const Quad& quad : quads) {
        if (quad.glyph()) {
            const auto found = cells.find(quad.cell);
            text.push_back(found == cells.end() ? '#' : found->second);
        }
    }
    return text;
}

std::vector<Quad> glyphsOf(const std::vector<Quad>& quads) {
    std::vector<Quad> glyphs;
    std::ranges::copy_if(quads, std::back_inserter(glyphs),
                         [](const Quad& quad) { return quad.glyph(); });
    return glyphs;
}

// The quads of `text` drawn alone at `anchor`: where a screen should have put the same text.
std::vector<Quad> alone(Renderer& renderer, const Font& font, std::string_view text,
                        math::Vec2 anchor, float cap, Font::Align align = Font::Align::Left) {
    return frame(renderer,
                 [&](Renderer& r) { font.draw(r, text, anchor, cap, screens::kCream, align); });
}

// The glyph quads of `quads` from the left of the canvas to the right. The run hud submits its
// line from the right, so this is the order it reads in.
std::vector<Quad> leftToRight(const std::vector<Quad>& quads) {
    std::vector<Quad> glyphs = glyphsOf(quads);
    std::ranges::sort(glyphs, {}, [](const Quad& quad) { return quad.left(); });
    return glyphs;
}

std::vector<Quad> shapesOf(const std::vector<Quad>& quads) {
    std::vector<Quad> shapes;
    std::ranges::copy_if(quads, std::back_inserter(shapes),
                         [](const Quad& quad) { return quad.shape(); });
    return shapes;
}

// `near` is a macro in the Windows headers.
bool about(float a, float b, float tolerance = 1e-3F) {
    return a - b < tolerance && b - a < tolerance;
}

bool sameRect(const Quad& quad, float x, float y, float w, float h) {
    return about(quad.rect[0], x) && about(quad.rect[1], y) && about(quad.rect[2], w) &&
           about(quad.rect[3], h);
}

// The eight shapes every screen has, in the order they are submitted.
struct Chrome {
    Quad panel;
    Quad fade;
    Quad accent;
    Quad line;
    Quad confirm;
    Quad confirmChip;
    Quad back;
    Quad backChip;
};

Chrome chromeOf(const std::vector<Quad>& quads) {
    const std::vector<Quad> shapes = shapesOf(quads);
    REQUIRE(shapes.size() == 8);
    return {.panel = shapes[0],
            .fade = shapes[1],
            .accent = shapes[2],
            .line = shapes[3],
            .confirm = shapes[4],
            .confirmChip = shapes[5],
            .back = shapes[6],
            .backChip = shapes[7]};
}

// The three screens with the mockups' numbers, by name.
struct Screen {
    const char* name;
    std::function<void(Renderer&, const Font&)> draw;
    math::Vec4 accent;
    math::Vec4 other; // the accent this screen must not use
};

std::vector<Screen> everyScreen() {
    return {
        {.name = "menu",
         .draw = [](Renderer& r, const Font& f) { screens::drawMenu(r, f, 1782); },
         .accent = screens::kTeal,
         .other = screens::kCoral},
        {.name = "pause",
         .draw = [](Renderer& r, const Font& f) { screens::drawPause(r, f, 38, 13); },
         .accent = screens::kTeal,
         .other = screens::kCoral},
        {.name = "game over",
         .draw = [](Renderer& r,
                    const Font& f) { screens::drawGameOver(r, f, 71, 22, 1782, false); },
         .accent = screens::kCoral,
         .other = screens::kTeal},
    };
}

} // namespace

// ------------------------------------------------------------------ the grid, as data
// Rows that must not run into each other. The first version of the game over put the labels on
// the shared row, and the hero number, taller than the others, grew up through them.
static_assert(screens::kLabelBaseline > screens::kValueBaseline + screens::kValueCap + 0.5F,
              "a label clears the number under it");
static_assert(screens::kHeroLabelBaseline > screens::kValueBaseline + screens::kHeroCap + 0.5F,
              "the game over's labels clear the hero number");
static_assert(screens::kHeroLabelBaseline > screens::kCoinsBaseline + screens::kValueCap + 0.5F,
              "and the coins beside it");
static_assert(screens::kCoinsBaseline > screens::kBestBaseline + screens::kBestCap + 0.5F,
              "the coins clear the best line under them");
static_assert(screens::kSeparatorRow > screens::kHeroLabelBaseline + screens::kLabelCap + 0.5F,
              "the separator clears the highest labels");
static_assert(screens::kHeadingBaseline > screens::kSeparatorRow + screens::kAccentSize.y + 1.0F,
              "a heading stands clear above the separator");
static_assert(screens::kEditionBaseline > screens::kSeparatorRow + screens::kAccentSize.y + 1.0F);
static_assert(screens::kTitleBaseline > screens::kEditionBaseline + screens::kEditionCap + 1.0F,
              "the title clears the line under it");
static_assert(screens::kBestBaseline > screens::kConfirmRow + screens::kButtonSize.y + 2.0F,
              "the lowest number clears the buttons");
static_assert(screens::kConfirmRow > screens::kBackRow + screens::kButtonSize.y + 1.0F,
              "the two buttons do not touch");
static_assert(screens::kBackRow > 5.0F, "and the lower one is off the canvas' bottom edge");
// The top-left corner is kept for the portrait and the speech bubble of M4.18.
static_assert(screens::kTitleBaseline + screens::kTitleCap < 80.0F);
static_assert(screens::kHeadingBaseline + screens::kPausedCap < 80.0F);
// The panel's two parts overlap, and a button with its chip stays on the solid part.
static_assert(screens::kPanelOverlap > 0.0F);
static_assert(screens::kButtonX + screens::kButtonSize.x < screens::kPanelSolid);
static_assert(screens::kChipSize.y < screens::kButtonSize.y);
static_assert(screens::kLineX + screens::kLineWidth < screens::kPanelSolid);
// One accent a screen, never the two.
static_assert(!(screens::kTeal == screens::kCoral));
static_assert(screens::kPanelColor.w < 1.0F && screens::kPanelColor.w > 0.9F,
              "the panel lets a little of the scene through");

TEST_CASE("The screens' words are ones the font can draw", "[game][screens]") {
    for (const std::string_view word : kEveryWord) {
        INFO(word);
        CHECK(!word.empty());
        CHECK(std::ranges::all_of(word, [](char c) { return c >= ' ' && c <= '~'; }));
    }
    STATIC_CHECK(screens::kTitleLead == "42");
    STATIC_CHECK(screens::kTitleTail == "RUN");
    // The two keys main maps to a screen's buttons: confirm is Space and back is Q.
    STATIC_CHECK(screens::kConfirmKey == "Space");
    STATIC_CHECK(screens::kBackKey == "Q");
}

TEST_CASE("screens::groupedNumber puts a comma between thousands", "[game][screens]") {
    std::array<char, screens::kMaxNumberText> buffer{};

    SECTION("up to three digits: no comma") {
        CHECK(screens::groupedNumber(buffer, 0) == "0");
        CHECK(screens::groupedNumber(buffer, 7) == "7");
        CHECK(screens::groupedNumber(buffer, 42) == "42");
        CHECK(screens::groupedNumber(buffer, 999) == "999");
    }
    SECTION("a comma every three digits, counted from the right") {
        CHECK(screens::groupedNumber(buffer, 1000) == "1,000");
        CHECK(screens::groupedNumber(buffer, 1782) == "1,782");
        CHECK(screens::groupedNumber(buffer, 12345) == "12,345");
        CHECK(screens::groupedNumber(buffer, 123456) == "123,456");
        CHECK(screens::groupedNumber(buffer, 1234567) == "1,234,567");
        CHECK(screens::groupedNumber(buffer, 100000000) == "100,000,000");
    }
    SECTION("clamped to [0, kMaxNumber]") {
        CHECK(screens::groupedNumber(buffer, screens::kMaxNumber) == "999,999,999");
        CHECK(screens::groupedNumber(buffer, screens::kMaxNumber + 1) == "999,999,999");
        CHECK(screens::groupedNumber(buffer, 2000000000) == "999,999,999");
        CHECK(screens::groupedNumber(buffer, -1) == "0");
        CHECK(screens::groupedNumber(buffer, -1782) == "0");
    }
    SECTION("metersText adds a space and a lower-case m") {
        CHECK(screens::metersText(buffer, 0) == "0 m");
        CHECK(screens::metersText(buffer, 71) == "71 m");
        CHECK(screens::metersText(buffer, 1782) == "1,782 m");
        CHECK(screens::metersText(buffer, -5) == "0 m");
    }
    SECTION("the longest text fits the buffer, and the result points into it") {
        const std::string_view longest = screens::metersText(buffer, screens::kMaxNumber);
        CHECK(longest == "999,999,999 m");
        CHECK(longest.size() <= buffer.size());
        CHECK(longest.data() == buffer.data());
    }
    SECTION("never allocates") {
        const std::size_t before = g_allocations;
        const std::size_t length = screens::metersText(buffer, 1234567).size() +
                                   screens::groupedNumber(buffer, 987654321).size();
        CHECK(g_allocations == before);
        CHECK(length == 11 + 11);
    }
}

TEST_CASE("Every screen is a panel, a heading, a separator and two buttons",
          "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();

    for (const Screen& screen : everyScreen()) {
        DYNAMIC_SECTION(screen.name) {
            const std::vector<Quad> quads =
                frame(renderer, [&](Renderer& r) { screen.draw(r, font); });
            const Chrome chrome = chromeOf(quads);
            const std::array<float, 4> accent = asArray(screen.accent);

            SECTION("the panel comes first: solid from the left edge, then a fade to nothing") {
                CHECK(sameRect(quads[0], 0.0F, 0.0F, screens::kPanelSolid + screens::kPanelOverlap,
                               Renderer::kCanvasHeight));
                CHECK(quads[0].fill == asArray(screens::kPanelColor));
                CHECK(quads[0].fillRight == asArray(screens::kPanelColor));
                CHECK(sameRect(quads[1], screens::kPanelSolid, 0.0F, screens::kPanelFade,
                               Renderer::kCanvasHeight));
                CHECK(quads[1].fill == asArray(screens::kPanelColor));
                // To the same colour with no alpha: a fade to black would show a dark band.
                CHECK(quads[1].fillRight[0] == screens::kPanelColor.x);
                CHECK(quads[1].fillRight[1] == screens::kPanelColor.y);
                CHECK(quads[1].fillRight[2] == screens::kPanelColor.z);
                CHECK(quads[1].fillRight[3] == 0.0F);
                // Two translucent quads that only touch show a seam: these overlap.
                CHECK(chrome.panel.right() > chrome.fade.left());
            }
            SECTION("the separator: a slanted bar in the accent and a thin line") {
                CHECK(sameRect(chrome.accent, screens::kAccentX, screens::kSeparatorRow,
                               screens::kAccentSize.x, screens::kAccentSize.y));
                CHECK(chrome.accent.fill == accent);
                // Top left and bottom right, by the bar's whole height: a slant, not a notch.
                CHECK(chrome.accent.cut == std::array<float, 4>{screens::kAccentSize.y, 0.0F,
                                                                screens::kAccentSize.y, 0.0F});
                CHECK(chrome.line.rect[3] == screens::kLineThickness);
                CHECK(chrome.line.left() > chrome.accent.right());
                CHECK(chrome.line.bottom() > chrome.accent.bottom());
                CHECK(chrome.line.top() < chrome.accent.top());
            }
            SECTION("the confirm button is filled with the accent, the back one outlined") {
                CHECK(sameRect(chrome.confirm, screens::kButtonX, screens::kConfirmRow,
                               screens::kButtonSize.x, screens::kButtonSize.y));
                CHECK(chrome.confirm.fill == accent);
                CHECK(chrome.confirm.borderWidth == 0.0F);
                CHECK(sameRect(chrome.back, screens::kButtonX, screens::kBackRow,
                               screens::kButtonSize.x, screens::kButtonSize.y));
                CHECK(chrome.back.fill == asArray(screens::kPlainFill));
                CHECK(chrome.back.border == asArray(screens::kOutline));
                CHECK(chrome.back.borderWidth == screens::kButtonBorder);
                for (const Quad& plate : {chrome.confirm, chrome.back}) {
                    CHECK(plate.cut == std::array<float, 4>{0.0F, 0.0F, screens::kButtonCut, 0.0F});
                    CHECK(plate.radius == 0.0F);
                }
            }
            SECTION("each button's key sits on a rounded chip, centred in its right end") {
                const auto check = [](const Quad& chip, const Quad& plate) {
                    CHECK(about(chip.rect[2], screens::kChipSize.x));
                    CHECK(about(chip.rect[3], screens::kChipSize.y));
                    CHECK(chip.radius == screens::kChipRadius);
                    CHECK(about(plate.right() - chip.right(), screens::kChipInset));
                    CHECK(about(chip.bottom() - plate.bottom(), plate.top() - chip.top()));
                    CHECK(chip.fill[3] == 1.0F);
                };
                check(chrome.confirmChip, chrome.confirm);
                check(chrome.backChip, chrome.back);
                // On the accent the chip is the accent, darker: cream text reads on it.
                for (std::size_t i = 0; i < 3; ++i) {
                    CHECK(chrome.confirmChip.fill[i] < 0.5F * accent[i]);
                    CHECK(chrome.confirmChip.fill[i] > 0.0F);
                }
                CHECK(chrome.backChip.fill == asArray(screens::kPlainChip));
            }
            SECTION("a button's label and its key are centred on the plate by their capitals") {
                // Text hangs from its baseline: half a capital under the plate's middle centres
                // the capitals. The glyphs right after a plate are its label's, and those right
                // after a chip its key's: each must sit where the same word drawn alone does.
                const auto after = [&](const Quad& shape) {
                    const auto at = std::ranges::find_if(
                        quads, [&](const Quad& quad) { return quad.rect == shape.rect; });
                    REQUIRE(at != quads.end());
                    REQUIRE(at + 1 != quads.end());
                    return *(at + 1);
                };
                const std::string all = spelled(quads, cellsOf(renderer, font));
                const std::vector<Quad> glyphs = glyphsOf(quads);
                const auto wordAt = [&](const Quad& first) {
                    // The run of glyphs from `first` to the next shape, as text.
                    const auto at = std::ranges::find_if(
                        glyphs, [&](const Quad& quad) { return quad.rect == first.rect; });
                    REQUIRE(at != glyphs.end());
                    return static_cast<std::size_t>(at - glyphs.begin());
                };
                for (const Quad& plate : {chrome.confirm, chrome.back}) {
                    const float middle = 0.5F * (plate.bottom() + plate.top());
                    const Quad first = after(plate);
                    REQUIRE(first.glyph());
                    const std::string letter(1, all.at(wordAt(first)));
                    const std::vector<Quad> expected =
                        alone(renderer, font, letter,
                              math::Vec2(screens::kButtonLabelX,
                                         middle - (0.5F * screens::kButtonLabelCap)),
                              screens::kButtonLabelCap);
                    REQUIRE(expected.size() == 1);
                    CHECK(about(first.rect[0], expected[0].rect[0]));
                    CHECK(about(first.rect[1], expected[0].rect[1]));
                    CHECK(about(first.rect[3], expected[0].rect[3]));
                }
                const std::array<std::pair<Quad, std::string_view>, 2> keys{{
                    {chrome.confirmChip, screens::kConfirmKey},
                    {chrome.backChip, screens::kBackKey},
                }};
                for (const auto& [chip, key] : keys) {
                    const float middle = 0.5F * (chip.bottom() + chip.top());
                    const std::vector<Quad> expected =
                        alone(renderer, font, key,
                              math::Vec2(0.5F * (chip.left() + chip.right()),
                                         middle - (0.5F * screens::kChipCap)),
                              screens::kChipCap, Font::Align::Center);
                    const Quad first = after(chip);
                    REQUIRE(first.glyph());
                    CHECK(about(first.rect[0], expected.front().rect[0]));
                    CHECK(about(first.rect[1], expected.front().rect[1]));
                    // The key is centred: as much chip left of the word as right of it.
                    CHECK(first.left() > chip.left());
                }
            }
            SECTION("one accent: the other screen's colour is nowhere") {
                const std::array<float, 4> other = asArray(screen.other);
                for (const Quad& quad : quads) {
                    CHECK(quad.fill != other);
                    CHECK(quad.border != other);
                }
                // At the least the separator's bar and the confirm button.
                CHECK(std::ranges::count_if(
                          quads, [&](const Quad& quad) { return quad.fill == accent; }) >= 2);
            }
            SECTION("text lies on top: every shape under a glyph was submitted before it") {
                for (std::size_t i = 0; i < quads.size(); ++i) {
                    if (!quads[i].glyph()) {
                        continue;
                    }
                    const float x = 0.5F * (quads[i].left() + quads[i].right());
                    const float y = 0.5F * (quads[i].bottom() + quads[i].top());
                    for (std::size_t j = i + 1; j < quads.size(); ++j) {
                        const bool covers = !quads[j].glyph() && x > quads[j].left() &&
                                            x < quads[j].right() && y > quads[j].bottom() &&
                                            y < quads[j].top();
                        INFO("glyph " << i << " under shape " << j);
                        CHECK(!covers);
                    }
                }
            }
            SECTION("everything but the panel stays on it, and off Mint's corner above y 82") {
                // The corner is the view's to fill, with what the narrator has up (M4.18c):
                // her frame's lowest edge is at 83.2, and no screen reaches that high.
                for (std::size_t i = 2; i < quads.size(); ++i) {
                    INFO("quad " << i);
                    CHECK(quads[i].shape() != quads[i].glyph()); // a screen draws no picture
                    CHECK(quads[i].left() >= 5.0F);
                    CHECK(quads[i].right() <= screens::kPanelSolid + screens::kPanelFade);
                    CHECK(quads[i].bottom() >= 5.0F);
                    CHECK(quads[i].top() <= 82.0F);
                }
            }
            SECTION("the layout hangs from the left edge: the same at 4:3, 16:9 and 21:9") {
                const auto at = [&](int width, int height) {
                    return frame(
                        renderer, [&](Renderer& r) { screen.draw(r, font); }, width, height);
                };
                const std::vector<Quad> square = at(1024, 768);
                const std::vector<Quad> wide = at(2560, 1080);
                REQUIRE(square.size() == quads.size());
                REQUIRE(wide.size() == quads.size());
                for (std::size_t i = 0; i < quads.size(); ++i) {
                    CHECK(square[i].rect == quads[i].rect);
                    CHECK(wide[i].rect == quads[i].rect);
                }
                // And at 4:3, the narrowest, the whole panel is still on the canvas.
                CHECK(screens::kPanelSolid + screens::kPanelFade < 100.0F * 4.0F / 3.0F);
            }
            SECTION("a frame of it allocates nothing") {
                renderer.beginFrame(1600, 900, engine::Camera{});
                const std::size_t before = g_allocations;
                screen.draw(renderer, font);
                CHECK(g_allocations == before);
                uicapture::quads.reserve(256);
                (void)renderer.endFrame();
            }
        }
    }
}

TEST_CASE("screens::drawMenu: the title in two colours, the best distance, start and quit",
          "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();
    const auto cells = cellsOf(renderer, font);

    SECTION("with a best: every line of the mockup, in order") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawMenu(r, font, 1782); });
        CHECK(spelled(quads, cells) ==
              "42RUNBANGKOKEDITIONPERSONALBEST1,782mStartrunSpaceQuitgameQ");
    }
    SECTION("no best yet: no label and no number, the rest unchanged") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawMenu(r, font, 0); });
        CHECK(spelled(quads, cells) == "42RUNBANGKOKEDITIONStartrunSpaceQuitgameQ");
        CHECK(shapesOf(quads).size() == 8);
    }
    SECTION("the title: 42 in cream, RUN in the accent, one word on one baseline") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawMenu(r, font, 0); });
        std::vector<Quad> glyphs;
        std::ranges::copy_if(quads, std::back_inserter(glyphs),
                             [](const Quad& quad) { return quad.glyph(); });
        REQUIRE(glyphs.size() >= 5);
        CHECK(glyphs[0].fill == asArray(screens::kCream));
        CHECK(glyphs[1].fill == asArray(screens::kCream));
        for (std::size_t i = 2; i < 5; ++i) {
            CHECK(glyphs[i].fill == asArray(screens::kTeal));
        }
        // RUN starts where 42's pen stopped: the R is as far from the 2 as in one string.
        const std::vector<Quad> whole = frame(renderer, [&](Renderer& r) {
            font.draw(r, "42RUN", math::Vec2(screens::kMargin, screens::kTitleBaseline),
                      screens::kTitleCap, screens::kCream);
        });
        REQUIRE(whole.size() == 5);
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(about(glyphs[i].rect[0], whole[i].rect[0]));
            CHECK(about(glyphs[i].rect[1], whole[i].rect[1]));
        }
        // And the whole title stays on the solid part of the panel.
        CHECK(screens::kMargin + font.width("42RUN", screens::kTitleCap) < screens::kPanelSolid);
    }
    SECTION("the headings are bolder than the font, the labels lighter") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawMenu(r, font, 1782); });
        bool bolder = false;
        bool lighter = false;
        for (const Quad& quad : quads) {
            bolder = bolder || (quad.glyph() && quad.weight > 0.0F);
            lighter = lighter || (quad.glyph() && quad.weight < 0.0F);
        }
        CHECK(bolder);
        CHECK(lighter);
    }
}

TEST_CASE("screens::drawPause: the run so far, resume and quit", "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();
    const auto cells = cellsOf(renderer, font);

    SECTION("every line of the mockup, in order") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawPause(r, font, 38, 13); });
        CHECK(spelled(quads, cells) == "PAUSEDDISTANCE38mCOINS13ResumerunSpaceQuitgameQ");
    }
    SECTION("the numbers are the ones given, grouped") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawPause(r, font, 12345, 1204); });
        CHECK(spelled(quads, cells) == "PAUSEDDISTANCE12,345mCOINS1,204ResumerunSpaceQuitgameQ");
    }
    SECTION("the heading stays on the solid part of the panel") {
        CHECK(screens::kMargin + font.width(screens::kPaused, screens::kPausedCap) <
              screens::kPanelSolid);
    }
    SECTION("the labels stand on the shared label row") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawPause(r, font, 38, 13); });
        const std::vector<Quad> glyphs = glyphsOf(quads);
        const std::size_t at = spelled(quads, cells).find("DISTANCE");
        REQUIRE(at < glyphs.size());
        const std::vector<Quad> expected =
            alone(renderer, font, screens::kDistanceLabel,
                  math::Vec2(screens::kMargin, screens::kLabelBaseline), screens::kLabelCap);
        CHECK(about(glyphs[at].rect[0], expected.front().rect[0]));
        CHECK(about(glyphs[at].rect[1], expected.front().rect[1]));
    }
    SECTION("the coins are amber, the distance cream") {
        const std::vector<Quad> quads =
            frame(renderer, [&](Renderer& r) { screens::drawPause(r, font, 38, 13); });
        CHECK(std::ranges::count_if(quads, [](const Quad& quad) {
                  return quad.glyph() && quad.fill == asArray(screens::kAmber);
              }) == 2); // "13"
    }
}

TEST_CASE("screens::drawFace: one picture quad in a cut-corner frame", "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const math::Vec2 origin(20.0F, 30.0F);

    SECTION("the picture, as painted, inside an outline in the accent") {
        const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
            screens::drawFace(r, game::Face::Wow, origin, screens::kFaceSize, screens::kCoral);
        });
        REQUIRE(quads.size() == 1);
        const Quad& face = quads.front();
        CHECK(face.picture());
        CHECK(static_cast<int>(engine::UiSource::Picture) == 2); // what ui.frag compares with
        CHECK(sameRect(face, origin.x, origin.y, screens::kFaceSize, screens::kFaceSize));
        // White on both sides: the fill multiplies the painting, so anything else tints it, and
        // the default, all zeros, would hide it.
        CHECK(face.fill == std::array<float, 4>{1.0F, 1.0F, 1.0F, 1.0F});
        CHECK(face.fillRight == face.fill);
        CHECK(face.border == asArray(screens::kCoral));
        CHECK(face.borderWidth > 0.0F);
        CHECK(face.radius == 0.0F);
    }
    SECTION("the top-left and the bottom-right corner are cut, the other two are square") {
        const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
            screens::drawFace(r, game::Face::Focus, origin, screens::kFaceSize, screens::kTeal);
        });
        REQUIRE(quads.size() == 1);
        // Top left, top right, bottom right, bottom left, as UiQuad::cut lists them.
        const std::array<float, 4> cut = quads.front().cut;
        CHECK(cut[0] > 0.0F);
        CHECK(cut[1] == 0.0F);
        CHECK(cut[2] == cut[0]);
        CHECK(cut[3] == 0.0F);
        CHECK(cut[0] < 0.5F * screens::kFaceSize); // the two cuts do not meet
    }
    SECTION("every face reads its own cell of the atlas") {
        for (int i = 0; i < game::kFaceCount; ++i) {
            const auto which = static_cast<game::Face>(i);
            const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
                screens::drawFace(r, which, origin, screens::kFaceSize, screens::kTeal);
            });
            REQUIRE(quads.size() == 1);
            INFO("face " << i);
            CHECK(quads.front().cell == asArray(game::faceCell(which)));
        }
    }
    SECTION("the frame keeps its proportions at another size") {
        const auto drawn = [&](float size) {
            const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
                screens::drawFace(r, game::Face::Grin, origin, size, screens::kTeal);
            });
            REQUIRE(quads.size() == 1);
            return quads.front();
        };
        const Quad screen = drawn(screens::kFaceSize);
        const Quad small = drawn(0.5F * screens::kFaceSize); // as in a run (M4.18c)
        CHECK(about(small.rect[2], 0.5F * screen.rect[2]));
        CHECK(about(small.rect[3], 0.5F * screen.rect[3]));
        CHECK(about(small.cut[0], 0.5F * screen.cut[0]));
        CHECK(about(small.borderWidth, 0.5F * screen.borderWidth));
        CHECK(small.cell == screen.cell); // the same picture, only smaller
    }
    SECTION("the frame's numbers are the mockup's: 105 pixels of 900, 6 in from the corner") {
        STATIC_CHECK(screens::kFaceSize > 11.0F);
        STATIC_CHECK(screens::kFaceSize < 12.5F);
        STATIC_CHECK(screens::kFaceCut * screens::kFaceSize > 1.5F);
        STATIC_CHECK(screens::kFaceCut * screens::kFaceSize < 2.1F);
        STATIC_CHECK(screens::kFaceBorder * screens::kFaceSize > 0.4F);
        STATIC_CHECK(screens::kFaceBorder * screens::kFaceSize < 0.7F);
        // Left of the heading's margin and inside the solid part of the panel.
        STATIC_CHECK(screens::kFaceLeft < screens::kMargin);
        STATIC_CHECK(screens::kFaceLeft + screens::kFaceSize < screens::kPanelSolid);
        // Clear of the headings below it.
        STATIC_CHECK(Renderer::kCanvasHeight - screens::kFaceTop - screens::kFaceSize >
                     screens::kTitleBaseline + screens::kTitleCap);
    }
}

TEST_CASE("screens::drawGameOver: the distance, the coins, then the best or NEW BEST",
          "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();
    const auto cells = cellsOf(renderer, font);
    const std::array<float, 4> coral = asArray(screens::kCoral);

    SECTION("an ordinary run: its distance, its coins and the best to beat") {
        const std::vector<Quad> quads = frame(
            renderer, [&](Renderer& r) { screens::drawGameOver(r, font, 71, 22, 1782, false); });
        CHECK(spelled(quads, cells) ==
              "GAMEOVERDISTANCE71mCOINS22BEST1,782mRetryrunSpaceQuitgameQ");
    }
    SECTION("a record: NEW BEST in the accent, in place of the best line") {
        const std::vector<Quad> quads = frame(
            renderer, [&](Renderer& r) { screens::drawGameOver(r, font, 1800, 40, 1800, true); });
        CHECK(spelled(quads, cells) ==
              "GAMEOVERDISTANCE1,800mCOINS40NEWBESTRetryrunSpaceQuitgameQ");
        // GAME OVER and NEW BEST: eight and seven coral letters.
        CHECK(std::ranges::count_if(quads, [&](const Quad& quad) {
                  return quad.glyph() && quad.fill == coral;
              }) == 8 + 7);
    }
    SECTION("the heading stays on the solid part of the panel") {
        CHECK(screens::kMargin + font.width(screens::kGameOver, screens::kGameOverCap) <
              screens::kPanelSolid);
    }
    SECTION("both labels stand on the raised row, clear of the tall distance under them") {
        // The distance here is taller than any other number. On the shared label row it grew
        // up through DISTANCE and COINS; the game over has a higher row for the two.
        const std::vector<Quad> quads = frame(
            renderer, [&](Renderer& r) { screens::drawGameOver(r, font, 71, 22, 1782, false); });
        const std::vector<Quad> glyphs = glyphsOf(quads);
        const std::string text = spelled(quads, cells);
        const std::size_t distance = text.find("DISTANCE");
        const std::size_t coins = text.find("COINS");
        const std::size_t number = text.find("71m");
        REQUIRE(distance < glyphs.size());
        REQUIRE(coins < glyphs.size());
        REQUIRE(number < glyphs.size());
        const std::vector<Quad> expected =
            alone(renderer, font, screens::kDistanceLabel,
                  math::Vec2(screens::kMargin, screens::kHeroLabelBaseline), screens::kLabelCap);
        CHECK(about(glyphs[distance].rect[0], expected.front().rect[0]));
        CHECK(about(glyphs[distance].rect[1], expected.front().rect[1]));
        // COINS on the same row. Round letters dip a texel under the baseline, so a C is
        // compared with a C, not with the D.
        const std::vector<Quad> coinsLabel =
            alone(renderer, font, screens::kCoinsLabel,
                  math::Vec2(screens::kColumn, screens::kHeroLabelBaseline), screens::kLabelCap);
        CHECK(about(glyphs[coins].rect[1], coinsLabel.front().rect[1]));
        // The hero number: capitals kHeroCap high from the value row, which ends under the
        // labels' baseline.
        const std::vector<Quad> hero =
            alone(renderer, font, "7", math::Vec2(screens::kMargin, screens::kValueBaseline),
                  screens::kHeroCap);
        CHECK(about(glyphs[number].rect[1], hero.front().rect[1]));
        CHECK(about(glyphs[number].rect[3], hero.front().rect[3]));
        CHECK(screens::kValueBaseline + screens::kHeroCap < screens::kHeroLabelBaseline);
    }
    SECTION("the second column keeps its place for a short run and moves for a long one") {
        const auto coinsLabelAt = [&](int meters) {
            const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
                screens::drawGameOver(r, font, meters, 5, 99, false);
            });
            // The C of COINS: the glyph where "COINS" starts in what the frame spells.
            std::vector<Quad> glyphs;
            std::ranges::copy_if(quads, std::back_inserter(glyphs),
                                 [](const Quad& quad) { return quad.glyph(); });
            const std::size_t at = spelled(quads, cells).find("COINS");
            REQUIRE(at < glyphs.size());
            const float x = glyphs[at].left();
            REQUIRE(x > 0.0F);
            return x;
        };
        std::array<char, screens::kMaxNumberText> buffer{};
        const float shortRun = coinsLabelAt(71);
        const float longRun = coinsLabelAt(123456);
        // Short: the fixed column. A glyph's quad starts its cell's margin left of the pen.
        CHECK(shortRun < screens::kColumn);
        CHECK(shortRun > screens::kColumn - 1.0F);
        // Long: a gap right of where the number ends.
        const float end =
            screens::kMargin + font.width(screens::metersText(buffer, 123456), screens::kHeroCap);
        CHECK(longRun > end);
        CHECK(longRun < end + screens::kColumnGap);
        CHECK(longRun > shortRun + 5.0F);
    }
    SECTION("the widest numbers still fit a 4:3 canvas, and no line runs into another") {
        const std::vector<Quad> quads = frame(renderer, [&](Renderer& r) {
            screens::drawGameOver(r, font, screens::kMaxNumber, screens::kMaxNumber,
                                  screens::kMaxNumber, false);
        });
        for (const Quad& quad : quads) {
            CHECK(quad.right() < 100.0F * 4.0F / 3.0F);
            CHECK(quad.left() >= 0.0F);
        }
        CHECK(spelled(quads, cells) == "GAMEOVERDISTANCE999,999,999mCOINS999,999,999BEST"
                                       "999,999,999mRetryrunSpaceQuitgameQ");
    }
}

TEST_CASE("screens::drawSpeech: the face, then a bubble with a tail, her name and her line",
          "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();
    const auto cells = cellsOf(renderer, font);
    // What she says is the story's (assets/story.txt); these two are the mockups' lines.
    constexpr std::string_view kLine{"Ready when you are."};
    constexpr std::string_view kOtherLine{"I can beat that."};
    const auto drawn = [&](std::string_view line, math::Vec4 accent, float scale = 1.0F) {
        return frame(renderer, [&](Renderer& r) {
            screens::drawSpeech(r, font, game::Face::Grin, line, accent, scale);
        });
    };
    const std::vector<Quad> quads = drawn(kLine, screens::kTeal);
    const std::array<float, 4> teal = asArray(screens::kTeal);
    const std::array<float, 4> fill = asArray(screens::kBubbleFill);
    // The face, the plate, the tail, the patch, then the text.
    REQUIRE(quads.size() > 4);
    const Quad& face = quads[0];
    const Quad& plate = quads[1];
    const Quad& tail = quads[2];
    const Quad& patch = quads[3];

    SECTION("the face comes first, in its frame at the top left") {
        CHECK(face.picture());
        CHECK(face.cell == asArray(game::faceCell(game::Face::Grin)));
        CHECK(about(face.left(), screens::kFaceLeft));
        CHECK(about(face.top(), Renderer::kCanvasHeight - screens::kFaceTop));
        CHECK(about(face.rect[2], screens::kFaceSize));
        CHECK(face.border == teal);
    }
    SECTION("the plate: right of the frame, centred on it, as wide as the text and its padding") {
        CHECK(plate.shape());
        CHECK(about(plate.left(), face.right() + screens::kBubbleGap));
        CHECK(about(plate.rect[3], screens::kBubbleHeight));
        CHECK(about(0.5F * (plate.bottom() + plate.top()), 0.5F * (face.bottom() + face.top())));
        const float text = font.width(kLine, screens::kLineCap);
        CHECK(about(plate.rect[2], screens::kBubblePadLeft + text + screens::kBubblePadRight));
        CHECK(plate.border == teal);
        CHECK(about(plate.borderWidth, screens::kBubbleBorder));
        // Only the bottom-right corner is cut: top left, top right, bottom right, bottom left.
        CHECK(plate.cut == std::array<float, 4>{0.0F, 0.0F, screens::kBubbleCut, 0.0F});
    }
    SECTION("the fill is opaque: the tail and the patch lie over the plate") {
        // With an alpha below 1 the overlap would blend twice and show as a darker block.
        STATIC_CHECK(screens::kBubbleFill.w == 1.0F);
        CHECK(plate.fill == fill);
        CHECK(plate.fillRight == fill);
        CHECK(tail.fill == fill);
        CHECK(patch.fill == fill);
    }
    SECTION("the tail: a square cut to an arrow, its tip in the gap, its middle on the edge") {
        CHECK(tail.shape());
        CHECK(about(tail.rect[2], screens::kBubbleTail));
        CHECK(about(tail.rect[3], screens::kBubbleTail));
        // Both left corners cut by half the side: the left half is the triangle.
        const float half = 0.5F * screens::kBubbleTail;
        CHECK(tail.cut == std::array<float, 4>{half, 0.0F, 0.0F, half});
        // The two cuts end on the plate's left edge, where the outline opens.
        CHECK(about(tail.left() + half, plate.left()));
        CHECK(about(0.5F * (tail.bottom() + tail.top()), 0.5F * (plate.bottom() + plate.top())));
        // The tip points at the frame and does not touch it.
        CHECK(tail.left() > face.right());
        CHECK(tail.left() < plate.left());
        CHECK(tail.border == teal);
        CHECK(about(tail.borderWidth, plate.borderWidth)); // one outline, plate and tail
        STATIC_CHECK(0.5F * screens::kBubbleTail < screens::kBubbleGap);
        STATIC_CHECK(screens::kBubbleTail < screens::kBubbleHeight);
    }
    SECTION("the patch hides the arrow's inner outline and leaves the plate's own whole") {
        CHECK(patch.shape());
        CHECK(patch.borderWidth == 0.0F);
        // It starts past the plate's outline, so that stays whole above and below the tail.
        CHECK(about(patch.left(), plate.left() + screens::kBubbleBorder));
        // And covers the arrow's right half: its right edge and both of its level edges.
        CHECK(patch.right() >= tail.right());
        CHECK(patch.bottom() <= tail.bottom());
        CHECK(patch.top() >= tail.top());
        // But stays a small box: clear of the text and inside the plate.
        CHECK(patch.right() < plate.left() + screens::kBubblePadLeft);
        CHECK(patch.top() < plate.top() - screens::kBubbleBorder);
        CHECK(patch.bottom() > plate.bottom() + screens::kBubbleBorder);
    }
    SECTION("the text: her name in the accent over the line in cream, on one left edge") {
        const std::vector<Quad> glyphs = glyphsOf(quads);
        CHECK(spelled(quads, cells) == "MINTReadywhenyouare.");
        REQUIRE(glyphs.size() == 4 + 16);
        for (std::size_t i = 0; i < glyphs.size(); ++i) {
            INFO("glyph " << i);
            CHECK(glyphs[i].fill == (i < 4 ? teal : asArray(screens::kCream)));
            // Inside the plate, clear of its outline.
            CHECK(glyphs[i].left() > plate.left() + screens::kBubbleBorder);
            CHECK(glyphs[i].right() < plate.right() - screens::kBubbleBorder);
            CHECK(glyphs[i].bottom() > plate.bottom() + screens::kBubbleBorder);
            CHECK(glyphs[i].top() < plate.top() - screens::kBubbleBorder);
        }
        // Each line where the same text drawn alone at its baseline would be.
        const float left = plate.left() + screens::kBubblePadLeft;
        const std::vector<Quad> name = alone(
            renderer, font, screens::kSpeaker,
            math::Vec2(left, plate.bottom() + screens::kSpeakerBaseline), screens::kSpeakerCap);
        const std::vector<Quad> line =
            alone(renderer, font, kLine, math::Vec2(left, plate.bottom() + screens::kLineBaseline),
                  screens::kLineCap);
        CHECK(about(glyphs[0].rect[0], name.front().rect[0]));
        CHECK(about(glyphs[0].rect[1], name.front().rect[1]));
        CHECK(about(glyphs[4].rect[0], line.front().rect[0]));
        CHECK(about(glyphs[4].rect[1], line.front().rect[1]));
        // The name is the smaller of the two and sits above the line.
        STATIC_CHECK(screens::kSpeakerCap < screens::kLineCap);
        STATIC_CHECK(screens::kSpeakerBaseline > screens::kLineBaseline + screens::kLineCap);
    }
    SECTION("the bubble follows its line: wider for a longer one, never narrower than the name") {
        const Quad longer = drawn("Ready when you are. Really.", screens::kTeal)[1];
        const Quad shorter = drawn("Go.", screens::kTeal)[1];
        const Quad none = drawn("", screens::kTeal)[1];
        CHECK(longer.rect[2] > plate.rect[2]);
        CHECK(shorter.rect[2] < plate.rect[2]);
        CHECK(about(longer.left(), plate.left())); // it grows to the right only
        const float name = font.width(screens::kSpeaker, screens::kSpeakerCap);
        CHECK(about(none.rect[2], screens::kBubblePadLeft + name + screens::kBubblePadRight));
        CHECK(shorter.rect[2] >= none.rect[2] - 1e-3F);
    }
    SECTION("the accent is the screen's: coral on the frame, the bubble, the tail and the name") {
        const std::vector<Quad> over = drawn(kOtherLine, screens::kCoral);
        const std::array<float, 4> coral = asArray(screens::kCoral);
        CHECK(over[0].border == coral);
        CHECK(over[1].border == coral);
        CHECK(over[2].border == coral);
        CHECK(glyphsOf(over).front().fill == coral);
        CHECK(glyphsOf(over)[4].fill == asArray(screens::kCream)); // the line stays cream
    }
    SECTION("a scale shrinks the whole corner toward the canvas' top-left, text and all") {
        // In a run the corner is smaller (M4.18c). Every quad keeps its place in the corner:
        // its distance from the left edge and from the top edge, and its size, times the scale.
        STATIC_CHECK(screens::kRunSpeechScale > 0.5F);
        STATIC_CHECK(screens::kRunSpeechScale < 1.0F);
        const float s = screens::kRunSpeechScale;
        const std::vector<Quad> shrunk = drawn(kLine, screens::kTeal, s);
        REQUIRE(shrunk.size() == quads.size());
        const float top = Renderer::kCanvasHeight;
        for (std::size_t i = 0; i < quads.size(); ++i) {
            INFO("quad " << i);
            CHECK(about(shrunk[i].left(), quads[i].left() * s, 2e-2F));
            CHECK(about(top - shrunk[i].top(), (top - quads[i].top()) * s, 2e-2F));
            CHECK(about(shrunk[i].rect[2], quads[i].rect[2] * s, 2e-2F));
            CHECK(about(shrunk[i].rect[3], quads[i].rect[3] * s, 2e-2F));
            CHECK(about(shrunk[i].borderWidth, quads[i].borderWidth * s));
            CHECK(about(shrunk[i].cut[0], quads[i].cut[0] * s));
            CHECK(about(shrunk[i].cut[2], quads[i].cut[2] * s));
            CHECK(shrunk[i].cell == quads[i].cell);     // the same picture and glyphs
            CHECK(shrunk[i].source == quads[i].source); // in the same order
        }
        // A scale of 1 is the default.
        const std::vector<Quad> whole = drawn(kLine, screens::kTeal, 1.0F);
        REQUIRE(whole.size() == quads.size());
        CHECK(whole[1].rect == quads[1].rect);
    }
}

TEST_CASE("screens::drawRunHud: a plate with the distance, a rule, the coin mark and the coins",
          "[game][screens][assets]") {
    uicapture::install();
    Renderer renderer = assets::makeRenderer();
    const Font font = assets::shippedFont();
    const auto cells = cellsOf(renderer, font);

    constexpr float kWide = 100.0F * 1600.0F / 900.0F; // the canvas' width at 16:9
    constexpr float kPlateBottom = 100.0F - screens::kRunTop - screens::kRunPlateHeight;
    constexpr float kPlateMiddle = kPlateBottom + (0.5F * screens::kRunPlateHeight);
    const auto hud = [&](int meters, int coins, int width = 1600, int height = 900) {
        return frame(
            renderer, [&](Renderer& r) { screens::drawRunHud(r, font, meters, coins); }, width,
            height);
    };

    SECTION("the plate goes first, in the corner, with two cut corners") {
        const std::vector<Quad> quads = hud(33, 12);
        REQUIRE(!quads.empty());
        const Quad& plate = quads.front(); // under everything: quads draw in submit order
        CHECK_FALSE(plate.glyph());
        CHECK(sameRect(plate, kWide - screens::kRunRight - screens::kRunPlateWidth, kPlateBottom,
                       screens::kRunPlateWidth, screens::kRunPlateHeight));
        CHECK(plate.fill == asArray(screens::kPanelColor));
        CHECK(plate.fillRight == asArray(screens::kPanelColor));
        CHECK(plate.cut ==
              std::array<float, 4>{screens::kRunPlateCut, 0.0F, screens::kRunPlateCut, 0.0F});
        CHECK(plate.borderWidth == 0.0F);
    }
    SECTION("it reads as the mockup does: the distance, m, the mark's 42, the coins") {
        CHECK(spelled(leftToRight(hud(33, 12)), cells) == "33m4212");
        CHECK(spelled(leftToRight(hud(1782, 245)), cells) == "1,782m42245");
        CHECK(spelled(leftToRight(hud(0, 0)), cells) == "0m420");
    }
    SECTION("the distance and its m are cream, the coins amber, both on one baseline") {
        const std::vector<Quad> glyphs = leftToRight(hud(1782, 245));
        REQUIRE(glyphs.size() == 11); // 1,782 m 42 245
        for (std::size_t i = 0; i < 6; ++i) {
            CHECK(glyphs[i].fill == asArray(screens::kCream));
        }
        for (std::size_t i = 8; i < 11; ++i) {
            CHECK(glyphs[i].fill == asArray(screens::kAmber));
        }
        // The last digit of each number, against the same digit drawn alone on the baseline.
        const float baseline = kPlateBottom + screens::kRunBaseline;
        const Quad two =
            alone(renderer, font, "2", math::Vec2(50.0F, baseline), screens::kRunDistanceCap)
                .front();
        CHECK(about(glyphs[4].bottom(), two.bottom()));
        CHECK(about(glyphs[4].rect[3], two.rect[3]));
        const Quad five =
            alone(renderer, font, "5", math::Vec2(50.0F, baseline), screens::kRunCoinsCap).front();
        CHECK(about(glyphs[10].bottom(), five.bottom()));
        CHECK(about(glyphs[10].rect[3], five.rect[3]));
        // The m is smaller than the digits beside it.
        CHECK(glyphs[5].rect[3] < glyphs[4].rect[3]);
    }
    SECTION("the coin mark: an amber octagon, a ring inside it, 42 in its middle") {
        const std::vector<Quad> quads = hud(33, 12);
        const std::vector<Quad> shapes = shapesOf(quads);
        REQUIRE(shapes.size() == 4); // the plate, the mark's rim and ring, the rule
        const Quad& rim = shapes[1];
        const Quad& ring = shapes[2];
        CHECK(about(rim.rect[2], screens::kRunCoinSize));
        CHECK(about(rim.rect[3], screens::kRunCoinSize));
        CHECK(about(rim.bottom() + (0.5F * rim.rect[3]), kPlateMiddle));
        CHECK(rim.fill == asArray(screens::kAmber));
        // A regular octagon: four equal cuts of 1 / (2 + sqrt 2) of the width.
        CHECK(about(rim.cut[0], screens::kRunCoinSize * 0.2929F));
        CHECK(rim.cut == std::array<float, 4>{rim.cut[0], rim.cut[0], rim.cut[0], rim.cut[0]});
        // The ring is a smaller octagon with the same middle, outlined in a darker amber.
        CHECK(ring.left() > rim.left());
        CHECK(ring.right() < rim.right());
        CHECK(about(ring.left() + ring.right(), rim.left() + rim.right()));
        CHECK(about(ring.bottom() + ring.top(), rim.bottom() + rim.top()));
        CHECK(about(ring.cut[0], ring.rect[2] * 0.2929F));
        CHECK(ring.borderWidth > 0.0F);
        CHECK(about(ring.border[0], screens::kAmber.x * screens::kRunCoinShade));
        CHECK(about(ring.border[1], screens::kAmber.y * screens::kRunCoinShade));
        // The 42 sits inside the ring.
        const std::vector<Quad> glyphs = leftToRight(quads);
        REQUIRE(glyphs.size() == 7); // 33 m 42 12
        for (const std::size_t i : {std::size_t{3}, std::size_t{4}}) {
            CHECK(glyphs[i].left() > rim.left());
            CHECK(glyphs[i].right() < rim.right());
            CHECK(glyphs[i].bottom() > rim.bottom());
            CHECK(glyphs[i].top() < rim.top());
        }
    }
    SECTION("the rule stands between the m and the mark, centred on the plate") {
        const std::vector<Quad> quads = hud(33, 12);
        const std::vector<Quad> shapes = shapesOf(quads);
        REQUIRE(shapes.size() == 4);
        const Quad& rim = shapes[1];
        const Quad& rule = shapes[3];
        CHECK(about(rule.rect[2], screens::kRunRuleSize.x));
        CHECK(about(rule.rect[3], screens::kRunRuleSize.y));
        CHECK(about(rule.bottom() + (0.5F * rule.rect[3]), kPlateMiddle));
        CHECK(about(rim.left() - rule.right(), screens::kRunRuleGap));
        const std::vector<Quad> glyphs = leftToRight(quads);
        REQUIRE(glyphs.size() == 7);
        CHECK(glyphs[2].right() < rule.left()); // the m
        CHECK(glyphs[2].right() > rule.left() - screens::kRunRuleGap - 1.0F);
    }
    SECTION("the digits hold still while the last one counts") {
        // 1 is the narrowest digit of the font and 4 the widest: without cells of one width
        // everything left of the changed digit would move.
        const std::vector<Quad> one = hud(1781, 241);
        const std::vector<Quad> four = hud(1784, 244);
        CHECK(one.front().rect == four.front().rect); // the plate
        const std::vector<Quad> a = leftToRight(one);
        const std::vector<Quad> b = leftToRight(four);
        REQUIRE(a.size() == b.size());
        std::size_t changed{0};
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i].cell == b[i].cell) {
                INFO("glyph " << i);
                CHECK(about(a[i].left(), b[i].left()));
                CHECK(about(a[i].bottom(), b[i].bottom()));
            } else {
                ++changed;
                // The two digits share a cell: their middles are close, not a digit apart.
                CHECK(about(a[i].left() + a[i].right(), b[i].left() + b[i].right(), 0.5F));
            }
        }
        CHECK(changed == 2);
        CHECK(shapesOf(one)[1].rect == shapesOf(four)[1].rect); // the coin mark
    }
    SECTION("every piece is on the plate, with room at both ends") {
        for (const auto& [meters, coins] :
             {std::pair{0, 0}, std::pair{33, 12}, std::pair{9999, 999},
              std::pair{screens::kMaxNumber, screens::kMaxNumber}}) {
            INFO(meters << " m, " << coins << " coins");
            const std::vector<Quad> quads = hud(meters, coins);
            const Quad& plate = quads.front();
            for (std::size_t i = 1; i < quads.size(); ++i) {
                // A glyph's quad starts its cell's margin outside the ink: the padding holds it.
                CHECK(quads[i].left() > plate.left() + 1.0F);
                CHECK(quads[i].right() < plate.right() - 1.0F);
                CHECK(quads[i].bottom() > plate.bottom());
                CHECK(quads[i].top() < plate.top());
            }
        }
    }
    SECTION("the plate grows to the left, and only when the numbers need it") {
        const Quad smallest = hud(0, 0).front();
        const Quad usual = hud(9999, 999).front();
        const Quad longest = hud(screens::kMaxNumber, screens::kMaxNumber).front();
        CHECK(about(smallest.rect[2], screens::kRunPlateWidth));
        CHECK(about(usual.rect[2], screens::kRunPlateWidth)); // a long run still fits
        CHECK(longest.rect[2] > screens::kRunPlateWidth + 10.0F);
        CHECK(about(longest.right(), smallest.right()));
        CHECK(about(longest.right(), kWide - screens::kRunRight));
        // Values past the clamp draw as the clamp.
        CHECK(hud(screens::kMaxNumber, 5).front().rect == hud(2'000'000'000, 5).front().rect);
        CHECK(spelled(leftToRight(hud(-7, -3)), cells) == "0m420");
    }
    SECTION("it hangs from the right edge of any window, and fits the narrowest") {
        constexpr float kNarrow = 100.0F * 4.0F / 3.0F;
        const std::vector<Quad> quads = hud(screens::kMaxNumber, screens::kMaxNumber, 800, 600);
        const Quad& plate = quads.front();
        CHECK(about(plate.right(), kNarrow - screens::kRunRight));
        CHECK(about(plate.bottom(), kPlateBottom));
        CHECK(plate.left() > 0.0F);
        // The same plate at 4K: the canvas is 100 units high whatever the window.
        CHECK(hud(33, 12, 3840, 2160).front().rect == hud(33, 12).front().rect);
    }
    SECTION("a frame of it allocates nothing") {
        renderer.beginFrame(1600, 900, engine::Camera{});
        const std::size_t before = g_allocations;
        screens::drawRunHud(renderer, font, 1782, 245);
        CHECK(g_allocations == before);
        uicapture::quads.reserve(256);
        (void)renderer.endFrame();
    }
}
