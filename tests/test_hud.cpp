// M2.8: the distance meter. The glyph meshes from tools/digits.py (assets/hud/), game::Hud's
// loading and right-aligned layout on the 100-unit canvas. Mesh creation goes through
// support/fake_gl.hpp; the submit path through the renderer is covered in test_game.

#include "engine/camera.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh_data.hpp"
#include "engine/obj.hpp"
#include "engine/renderer.hpp"
#include "game/hud.hpp"
#include "platform/fs/fs.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using fakegl::g;
using game::Hud;

namespace {

// Triangle counts tools/digits.py prints; the glyph set is the eleven files it writes.
// NOLINTBEGIN(bugprone-throwing-static-initialization)
const std::map<std::string, std::size_t> kTriangles{
    {"digit_0", 12}, {"digit_1", 3},  {"digit_2", 12}, {"digit_3", 14},
    {"digit_4", 8},  {"digit_5", 13}, {"digit_6", 16}, {"digit_7", 8},
    {"digit_8", 24}, {"digit_9", 17}, {"digit_m", 8},
};

// The capitals for the M4.7 screens, on the same 3 x 5 grid as the digits, in the 42 logo's
// style: square cells and half cells cut at 45 degrees (tools/digits.py).
const std::map<std::string, std::size_t> kLetterTriangles{
    {"letter_a", 14}, {"letter_b", 19}, {"letter_c", 8},  {"letter_d", 10}, {"letter_e", 10},
    {"letter_f", 8},  {"letter_g", 10}, {"letter_h", 10}, {"letter_i", 6},  {"letter_j", 8},
    {"letter_k", 8},  {"letter_l", 4},  {"letter_m", 8},  {"letter_n", 6},  {"letter_o", 12},
    {"letter_p", 12}, {"letter_q", 12}, {"letter_r", 15}, {"letter_s", 14}, {"letter_t", 4},
    {"letter_u", 8},  {"letter_v", 11}, {"letter_w", 8},  {"letter_x", 20}, {"letter_y", 11},
    {"letter_z", 10},
};
// NOLINTEND(bugprone-throwing-static-initialization)

// palette.png is 8 x 6 swatches, `white` at column 4, row 2 (tools/kitgen.py).
constexpr float kWhiteU = (4.0F + 0.5F) / 8.0F;
constexpr float kWhiteV = 1.0F - ((2.0F + 0.5F) / 6.0F);

// What every glyph file promises the HUD pass: `triangles` of them, flat in the XY plane, inside
// the 0.6 x 1 cell, facing +Z, on the white swatch, counter-clockwise.
void checkGlyph(const fs::path& dir, const std::string& name, std::size_t triangles) {
    INFO(name);
    const std::optional<engine::MeshData> loaded = engine::loadObj(dir / (name + ".obj"));
    REQUIRE(loaded.has_value());
    const engine::MeshData mesh = loaded.value_or(engine::MeshData{});
    CHECK(mesh.triangleCount() == triangles);

    for (const engine::Vertex& v : mesh.vertices) {
        CHECK(v.position.z == 0.0F); // flat, in the XY plane
        CHECK(v.position.x >= 0.0F); // cell: 0.6 wide, 1 high, origin bottom-left
        CHECK(v.position.x <= 0.6F + 1e-5F);
        CHECK(v.position.y >= 0.0F);
        CHECK(v.position.y <= 1.0F + 1e-5F);
        CHECK(v.normal == math::Vec3(0.0F, 0.0F, 1.0F)); // faces the ortho viewer
        CHECK_THAT(v.uv.x, Catch::Matchers::WithinAbs(static_cast<double>(kWhiteU), 1e-4));
        CHECK_THAT(v.uv.y, Catch::Matchers::WithinAbs(static_cast<double>(kWhiteV), 1e-4));
    }
    // Counter-clockwise seen from +Z: the z of the edge cross product is positive, so the
    // glyphs survive back-face culling in the HUD pass.
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const math::Vec3 a = mesh.vertices[mesh.indices[i]].position;
        const math::Vec3 b = mesh.vertices[mesh.indices[i + 1]].position;
        const math::Vec3 c = mesh.vertices[mesh.indices[i + 2]].position;
        CHECK(math::cross(b - a, c - a).z > 0.0F);
    }
}

// The glyph's ink sampled on a kSamples x kSamples grid per font cell (the cell is 3 x 5 of
// them, 0.2 m square): true where a triangle covers the point. The points sit off the centres,
// at (0.3, 0.6) of each sample, so none lies on a 45-degree cut and rounding never decides.
constexpr int kSamples = 10;
constexpr int kSampleCols = 3 * kSamples;
constexpr int kSampleRows = 5 * kSamples;

bool covers(const engine::MeshData& mesh, float x, float y) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const math::Vec3 a = mesh.vertices[mesh.indices[i]].position;
        const math::Vec3 b = mesh.vertices[mesh.indices[i + 1]].position;
        const math::Vec3 c = mesh.vertices[mesh.indices[i + 2]].position;
        const math::Vec3 p(x, y, 0.0F);
        // Inside a counter-clockwise triangle: on the left of all three edges.
        if (math::cross(b - a, p - a).z >= 0.0F && math::cross(c - b, p - b).z >= 0.0F &&
            math::cross(a - c, p - c).z >= 0.0F) {
            return true;
        }
    }
    return false;
}

std::vector<bool> inkOf(const fs::path& dir, const std::string& name) {
    const engine::MeshData mesh =
        engine::loadObj(dir / (name + ".obj")).value_or(engine::MeshData{});
    std::vector<bool> ink;
    ink.reserve(static_cast<std::size_t>(kSampleCols) * kSampleRows);
    const float step = 0.2F / static_cast<float>(kSamples);
    for (int row = 0; row < kSampleRows; ++row) {
        for (int col = 0; col < kSampleCols; ++col) {
            ink.push_back(covers(mesh, (static_cast<float>(col) + 0.3F) * step,
                                 (static_cast<float>(row) + 0.6F) * step));
        }
    }
    return ink;
}

// How much two glyphs differ, in font cells: the area inked in one and not in the other.
float cellsApart(const std::vector<bool>& a, const std::vector<bool>& b) {
    int differing = 0;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        differing += a[i] != b[i] ? 1 : 0;
    }
    return static_cast<float>(differing) / static_cast<float>(kSamples * kSamples);
}

} // namespace

// ------------------------------------------------------------------ the glyph meshes
TEST_CASE("The HUD glyphs are flat, white, counter-clockwise and inside their cell",
          "[game][hud][assets]") {
    const fs::path dir = fs::path(platform::fs::assetRoot()) / "hud";
    for (const auto& [name, triangles] : kTriangles) {
        checkGlyph(dir, name, triangles);
    }
    // Every digit uses the full cell height; 'm' is shorter.
    const engine::MeshData eight =
        engine::loadObj(dir / "digit_8.obj").value_or(engine::MeshData{});
    CHECK_THAT(eight.boundsMax.y, Catch::Matchers::WithinAbs(1.0, 1e-5));
    CHECK_THAT(eight.boundsMax.x, Catch::Matchers::WithinAbs(0.6, 1e-5));
    const engine::MeshData m = engine::loadObj(dir / "digit_m.obj").value_or(engine::MeshData{});
    CHECK(m.boundsMax.y < 0.7F);
}

TEST_CASE("No two digits are near-twins: the meter must read at a glance", "[game][hud][assets]") {
    // On a 3 x 5 grid with strokes one cell wide, an 8 with a plain bar differs from a 0 by the
    // single centre cell, and 1782 read as 1702 on the menu. The 8 is pinched at the waist for
    // that (tools/digits.py); this holds every pair of digits to more than a cell apart.
    const fs::path dir = fs::path(platform::fs::assetRoot()) / "hud";
    std::vector<std::vector<bool>> digits;
    digits.reserve(10);
    for (int d = 0; d < 10; ++d) {
        digits.push_back(inkOf(dir, "digit_" + std::to_string(d)));
    }
    float closest = 100.0F;
    for (std::size_t a = 0; a < digits.size(); ++a) {
        for (std::size_t b = a + 1; b < digits.size(); ++b) {
            INFO("digit " << a << " against digit " << b);
            const float apart = cellsApart(digits[a], digits[b]);
            CHECK(apart >= 1.4F);
            closest = std::min(closest, apart);
        }
    }
    CHECK(closest < 3.0F); // the measure works: some pair really is close, 0 and 8

    // The sampling itself: a 0 inks 12 of the 15 cells less its four cut corners, half a cell
    // each, and nothing differs from itself.
    int inked = 0;
    for (const bool on : digits[0]) {
        inked += on ? 1 : 0;
    }
    CHECK(std::abs(inked - ((12 - 2) * kSamples * kSamples)) <= 20); // 10 cells, within 2 %
    CHECK(cellsApart(digits[0], digits[0]) == 0.0F);

    SECTION("the letters that share a screen with their twin stay a cell apart too") {
        // "ESC TO QUIT" puts an O beside a Q, "BEST 1782 M" a B beside an 8. The Q's tail and
        // its square corner are half a cell each (0.9 as sampled); the corner alone was 0.5.
        CHECK(cellsApart(inkOf(dir, "letter_o"), inkOf(dir, "letter_q")) >= 0.75F);
        CHECK(cellsApart(inkOf(dir, "letter_b"), digits[8]) >= 1.0F);
    }
}

TEST_CASE("The HUD letters are the 26 capitals, each filling the digit cell",
          "[game][hud][assets]") {
    const fs::path dir = fs::path(platform::fs::assetRoot()) / "hud";
    REQUIRE(kLetterTriangles.size() == 26);
    for (const auto& [name, triangles] : kLetterTriangles) {
        checkGlyph(dir, name, triangles);

        // Capitals stand on the baseline and reach the top of the cell, like the digits, so a
        // line of mixed letters and digits is level. Every one but I touches both sides.
        const engine::MeshData mesh =
            engine::loadObj(dir / (name + ".obj")).value_or(engine::MeshData{});
        INFO(name);
        CHECK(mesh.boundsMin.y == 0.0F);
        CHECK_THAT(mesh.boundsMax.y, Catch::Matchers::WithinAbs(1.0, 1e-5));
        if (name != "letter_i") {
            CHECK(mesh.boundsMin.x == 0.0F);
            CHECK_THAT(mesh.boundsMax.x, Catch::Matchers::WithinAbs(0.6, 1e-5));
        }
    }
    // No two letters are the same mesh: a copy-paste slip in the font table.
    std::map<std::string, std::string> seen;
    for (const auto& [name, triangles] : kLetterTriangles) {
        const engine::MeshData mesh =
            engine::loadObj(dir / (name + ".obj")).value_or(engine::MeshData{});
        std::string key;
        for (const engine::Vertex& v : mesh.vertices) {
            key += std::to_string(v.position.x) + "," + std::to_string(v.position.y) + ";";
        }
        const auto [where, fresh] = seen.emplace(key, name);
        INFO(name << " against " << where->second);
        CHECK(fresh);
    }
}

// ------------------------------------------------------------------ Hud::load
TEST_CASE("Hud::load reads the digits, the m and the letters", "[game][hud][assets]") {
    fakegl::install();
    CHECK(Hud::load(platform::fs::assetRoot()).has_value());
    CHECK_FALSE(Hud::load(fs::path(platform::fs::assetRoot()) / "does_not_exist").has_value());
    STATIC_CHECK(Hud::kGlyphHeight > 0.0F);
    STATIC_CHECK(Hud::kAdvance > 0.0F);
    STATIC_CHECK(Hud::kMargin >= 0.0F);
    STATIC_CHECK(Hud::kMaxDigits >= 6); // 999 999 m is a 35-hour run at 8 m/s
}

// ------------------------------------------------------------------ digits + layout
namespace {
// What drawDistance does: whole metres, digitsOf, then layout over exactly the digits it produced.
std::size_t layoutMeters(float canvasWidth, float meters,
                         std::array<math::Vec2, Hud::kMaxDigits + 1>& origins) {
    std::array<int, Hud::kMaxDigits> digits{};
    const double clamped = std::clamp(static_cast<double>(meters), 0.0, 999'999'999.0);
    const std::size_t numDigits = Hud::digitsOf(static_cast<int>(clamped), digits);
    return Hud::layout(canvasWidth, std::span(digits).first(numDigits), origins);
}

// Hud::kMaxDigits as the int that FrameStats::hudElements counts in.
constexpr int kMaxDigits = static_cast<int>(Hud::kMaxDigits);

// A renderer over the fake GL, to count what drawDistance/drawScore submit.
engine::Renderer makeRenderer() {
    std::optional<engine::Renderer> renderer = engine::Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}
} // namespace

TEST_CASE("Hud::digitsOf writes the decimal digits units first", "[game][hud]") {
    std::array<int, Hud::kMaxDigits> digits{};
    SECTION("zero is one digit") {
        REQUIRE(Hud::digitsOf(0, digits) == 1);
        CHECK(digits[0] == 0);
    }
    SECTION("480 -> 0, 8, 4") {
        REQUIRE(Hud::digitsOf(480, digits) == 3);
        CHECK(digits[0] == 0);
        CHECK(digits[1] == 8);
        CHECK(digits[2] == 4);
    }
    SECTION("negative clamps to 0") {
        REQUIRE(Hud::digitsOf(-3, digits) == 1);
        CHECK(digits[0] == 0);
    }
    SECTION("the largest nine-digit value is nine nines") {
        REQUIRE(Hud::digitsOf(999'999'999, digits) == Hud::kMaxDigits);
        for (const int d : digits) {
            CHECK(d == 9);
        }
    }
    SECTION("a ten-digit value clamps to all nines, never to a truncated ten-digit number") {
        REQUIRE(Hud::digitsOf(1'000'000'000, digits) == Hud::kMaxDigits);
        for (const int d : digits) {
            CHECK(d == 9);
        }
        REQUIRE(Hud::digitsOf(2'147'483'647, digits) == Hud::kMaxDigits); // INT_MAX
        CHECK(digits[Hud::kMaxDigits - 1] == 9);
    }
}

TEST_CASE("Hud::drawDistance shows whole metres: truncated, clamped, plus the 'm'",
          "[game][hud][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    std::optional<Hud> loaded = Hud::load(platform::fs::assetRoot());
    REQUIRE(loaded.has_value());
    const Hud& hud = *loaded; // NOLINT(bugprone-unchecked-optional-access): REQUIRE above
    const auto elementsFor = [&](float meters) {
        renderer.beginFrame(1280, 720, engine::Camera{});
        hud.drawDistance(renderer, meters);
        return renderer.endFrame().hudElements;
    };
    CHECK(elementsFor(0.0F) == 2);                 // "0 m"
    CHECK(elementsFor(7.9F) == 2);                 // "7 m": truncated, never rounded up to 8
    CHECK(elementsFor(480.0F) == 4);               // "480 m"
    CHECK(elementsFor(-3.0F) == 2);                // "0 m"
    CHECK(elementsFor(1.0e12F) == kMaxDigits + 1); // all nines, no overflow
    CHECK(elementsFor(3.0e9F) == kMaxDigits + 1);  // past INT_MAX as a float: still nines
}

TEST_CASE("Hud::layout right-aligns '<meters> m' in the top-right corner", "[game][hud][assets]") {
    constexpr float kWidth = 177.78F; // 16:9 canvas
    std::array<math::Vec2, Hud::kMaxDigits + 1> origins{};

    SECTION("glyph count is the digit count plus the 'm'") {
        const std::array<int, 3> three{0, 8, 4};
        CHECK(Hud::layout(kWidth, std::span<const int>(three).first(1), origins) == 2);
        CHECK(Hud::layout(kWidth, three, origins) == 4);
        CHECK(layoutMeters(kWidth, 0.0F, origins) == 2);   // "0 m"
        CHECK(layoutMeters(kWidth, 480.0F, origins) == 4); // "480 m"
        CHECK(layoutMeters(kWidth, 12345.0F, origins) == 6);
        CHECK(layoutMeters(kWidth, 1.0e12F, origins) == Hud::kMaxDigits + 1); // all nines
    }
    SECTION("positions: the 'm' sits at the anchor, digits march left by the advance") {
        const std::size_t n = layoutMeters(kWidth, 480.0F, origins);
        REQUIRE(n == 4);
        const float top = 100.0F - Hud::kMargin - Hud::kGlyphHeight;
        const float anchor = kWidth - Hud::kMargin - (0.6F * Hud::kGlyphHeight); // m's left edge
        CHECK_THAT(origins[0].x, Catch::Matchers::WithinAbs(static_cast<double>(anchor), 1e-3));
        for (std::size_t i = 0; i < n; ++i) {
            INFO("glyph " << i);
            CHECK_THAT(origins[i].y, Catch::Matchers::WithinAbs(static_cast<double>(top), 1e-3));
            if (i > 0) {
                const float step = origins[i - 1].x - origins[i].x;
                CHECK_THAT(step,
                           Catch::Matchers::WithinAbs(static_cast<double>(Hud::kAdvance), 1e-3));
            }
        }
        // Nothing hangs past the right edge or above the top.
        CHECK(origins[0].x + (0.6F * Hud::kGlyphHeight) <= kWidth + 1e-3F);
        CHECK(top + Hud::kGlyphHeight <= 100.0F + 1e-3F);
    }
    SECTION("a wider canvas only moves the anchor") {
        const std::size_t n1 = layoutMeters(kWidth, 480.0F, origins);
        const float x1 = origins[0].x;
        std::array<math::Vec2, Hud::kMaxDigits + 1> wide{};
        const std::size_t n2 = layoutMeters(2.0F * kWidth, 480.0F, wide);
        CHECK(n1 == n2);
        CHECK_THAT(wide[0].x - x1, Catch::Matchers::WithinAbs(static_cast<double>(kWidth), 1e-3));
        CHECK(wide[0].y == origins[0].y);
    }
    SECTION("the longest value still fits a 4:3 canvas") {
        std::array<math::Vec2, Hud::kMaxDigits + 1> tight{};
        const std::size_t n = layoutMeters(133.33F, 1.0e12F, tight);
        CHECK(tight[n - 1].x >= 0.0F);
    }
    SECTION("row 1 without the unit: digits only, one row lower, units digit at the anchor") {
        const std::array<int, 3> three{5, 2, 1}; // 125
        const std::size_t n = Hud::layout(kWidth, three, origins, 1, false);
        CHECK(n == 3);
        const float top0 = 100.0F - Hud::kMargin - Hud::kGlyphHeight;
        const float top1 = top0 - Hud::kGlyphHeight - Hud::kRowGap;
        const float anchor = kWidth - Hud::kMargin - (0.6F * Hud::kGlyphHeight);
        CHECK_THAT(origins[0].x, Catch::Matchers::WithinAbs(static_cast<double>(anchor), 1e-3));
        for (std::size_t i = 0; i < n; ++i) {
            CHECK_THAT(origins[i].y, Catch::Matchers::WithinAbs(static_cast<double>(top1), 1e-3));
        }
        CHECK_THAT(origins[2].x, Catch::Matchers::WithinAbs(
                                     static_cast<double>(anchor - (2.0F * Hud::kAdvance)), 1e-3));
        // The two rows do not touch.
        CHECK(top1 + Hud::kGlyphHeight < top0);
        // Row 0 with the unit is the old behaviour, defaults included.
        CHECK(Hud::layout(kWidth, three, origins, 0, true) == 4);
        CHECK(Hud::layout(kWidth, three, origins) == 4);
        CHECK_THAT(origins[0].y, Catch::Matchers::WithinAbs(static_cast<double>(top0), 1e-3));
    }
}

TEST_CASE("Hud::drawScore draws digits only, under the distance", "[game][hud][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    std::optional<Hud> loaded = Hud::load(platform::fs::assetRoot());
    REQUIRE(loaded.has_value());
    const Hud& hud = *loaded; // NOLINT(bugprone-unchecked-optional-access): REQUIRE above

    SECTION("element counts: no 'm' on the score row") {
        const auto elementsFor = [&](int score) {
            renderer.beginFrame(1280, 720, engine::Camera{});
            hud.drawScore(renderer, score);
            return renderer.endFrame().hudElements;
        };
        CHECK(elementsFor(0) == 1);
        CHECK(elementsFor(7) == 1);
        CHECK(elementsFor(125) == 3);
        CHECK(elementsFor(-5) == 1);                     // clamps to "0"
        CHECK(elementsFor(2'000'000'000) == kMaxDigits); // nines
    }
    SECTION("both rows in one frame: the score sits one glyph height plus the gap lower") {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, engine::Camera{});
        hud.drawDistance(renderer, 480.0F); // 4 glyphs
        hud.drawScore(renderer, 12);        // 2 glyphs
        const engine::FrameStats stats = renderer.endFrame();
        CHECK(stats.hudElements == 6);
        REQUIRE(g.modelMatrices.size() >= 6);
        // The HUD draws come last and in submit order; translation y is the glyph origin.
        const std::size_t first = g.modelMatrices.size() - 6;
        const float distanceY = g.modelMatrices[first].at(1, 3);
        const float scoreY = g.modelMatrices[first + 4].at(1, 3);
        CHECK_THAT(distanceY - scoreY,
                   Catch::Matchers::WithinAbs(static_cast<double>(Hud::kGlyphHeight + Hud::kRowGap),
                                              1e-3));
        // Same right edge: the 'm' of the distance and the units digit of the score share x.
        CHECK_THAT(g.modelMatrices[first].at(0, 3) - g.modelMatrices[first + 4].at(0, 3),
                   Catch::Matchers::WithinAbs(0.0, 1e-3));
        // The score's two glyphs are a different mesh pair from an 'm' + digit: both are digits,
        // so the score row never submits the 'm' mesh (checked through the element count above).
    }
}

// ------------------------------------------------------------------ M4.7: centred text
TEST_CASE("Hud::textWidth: every glyph an advance wide but the last, which is a cell",
          "[game][hud]") {
    STATIC_CHECK(Hud::kAdvanceShare == 0.8F);
    STATIC_CHECK(Hud::kAdvance == Hud::kAdvanceShare * Hud::kGlyphHeight); // the meter's spacing
    STATIC_CHECK(Hud::kLetterCount == 26);
    STATIC_CHECK(Hud::kMaxTextLength >= 16); // "BEST 999999999 M"

    CHECK(Hud::textWidth(0, 10.0F) == 0.0F);
    CHECK_THAT(Hud::textWidth(1, 10.0F), Catch::Matchers::WithinAbs(6.0, 1e-5));
    CHECK_THAT(Hud::textWidth(2, 10.0F), Catch::Matchers::WithinAbs(14.0, 1e-5));
    CHECK_THAT(Hud::textWidth(5, 10.0F), Catch::Matchers::WithinAbs(38.0, 1e-5));
    CHECK_THAT(Hud::textWidth(5, 5.0F), Catch::Matchers::WithinAbs(19.0, 1e-5)); // scales
    CHECK(Hud::textWidth(3, 0.0F) == 0.0F);
}

TEST_CASE("Hud::drawText centres capitals and digits on a point", "[game][hud][assets]") {
    fakegl::install();
    engine::Renderer renderer = makeRenderer();
    const std::optional<Hud> loaded = Hud::load(platform::fs::assetRoot());
    REQUIRE(loaded.has_value());
    const Hud& hud = *loaded; // NOLINT(bugprone-unchecked-optional-access): REQUIRE above

    // The glyphs one drawText call submits, left to right: (x, y, scale) of each model matrix.
    struct Placed {
        float x;
        float y;
        float scale;
    };
    const auto draw = [&](std::string_view text, math::Vec2 center, float height) {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, engine::Camera{});
        hud.drawText(renderer, text, center, height);
        const int submitted = renderer.endFrame().hudElements;
        std::vector<Placed> placed;
        for (const math::Mat4& m : g.modelMatrices) {
            placed.push_back(Placed{.x = m.m[12], .y = m.m[13], .scale = m.m[0]});
            CHECK(m.m[5] == m.m[0]); // uniform in x and y
        }
        std::ranges::sort(placed, {}, &Placed::x);
        REQUIRE(std::cmp_equal(placed.size(), submitted));
        return placed;
    };
    const math::Vec2 center(80.0F, 40.0F);

    SECTION("one glyph: its cell is centred on the point") {
        const std::vector<Placed> placed = draw("A", center, 10.0F);
        REQUIRE(placed.size() == 1);
        CHECK_THAT(placed[0].x, Catch::Matchers::WithinAbs(80.0 - 3.0, 1e-4)); // half a 6-wide cell
        CHECK_THAT(placed[0].y, Catch::Matchers::WithinAbs(40.0 - 5.0, 1e-4)); // half the height
        CHECK(placed[0].scale == 10.0F);
    }
    SECTION("a word: one advance apart, the whole width centred") {
        const std::vector<Placed> placed = draw("42RUN", center, 10.0F);
        REQUIRE(placed.size() == 5);
        const float width = Hud::textWidth(5, 10.0F);
        CHECK_THAT(placed.front().x,
                   Catch::Matchers::WithinAbs(static_cast<double>(80.0F - (0.5F * width)), 1e-4));
        CHECK_THAT(placed.back().x + 6.0F,
                   Catch::Matchers::WithinAbs(static_cast<double>(80.0F + (0.5F * width)), 1e-4));
        for (std::size_t i = 1; i < placed.size(); ++i) {
            CHECK_THAT(placed[i].x - placed[i - 1].x, Catch::Matchers::WithinAbs(8.0, 1e-4));
            CHECK(placed[i].y == placed[0].y);
        }
    }
    SECTION("a space leaves a gap one advance wide and draws nothing") {
        const std::vector<Placed> placed = draw("A B", center, 10.0F);
        REQUIRE(placed.size() == 2);
        CHECK_THAT(placed[1].x - placed[0].x, Catch::Matchers::WithinAbs(16.0, 1e-4));
        // Still centred as three characters.
        CHECK_THAT(placed[0].x,
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(80.0F - (0.5F * Hud::textWidth(3, 10.0F))), 1e-4));
    }
    SECTION("anything without a glyph is a gap: lower case, punctuation") {
        CHECK(draw("a-b.c!m", center, 10.0F).empty());
        CHECK(draw("", center, 10.0F).empty());
        CHECK(draw("   ", center, 10.0F).empty());
        CHECK(draw("A:Z 0-9", center, 10.0F).size() == 4);
    }
    SECTION("every capital and every digit has a glyph") {
        CHECK(draw("ABCDEFGHIJKLM", center, 4.0F).size() == 13);
        CHECK(draw("NOPQRSTUVWXYZ", center, 4.0F).size() == 13);
        CHECK(draw("0123456789", center, 4.0F).size() == 10);
    }
    SECTION("a line longer than kMaxTextLength is cut, and centred as the cut line") {
        const std::string longLine(Hud::kMaxTextLength + 10, 'X');
        const std::vector<Placed> placed = draw(longLine, center, 4.0F);
        REQUIRE(placed.size() == Hud::kMaxTextLength);
        const float width = Hud::textWidth(Hud::kMaxTextLength, 4.0F);
        CHECK_THAT(placed.front().x,
                   Catch::Matchers::WithinAbs(static_cast<double>(80.0F - (0.5F * width)), 1e-3));
    }
    SECTION("letters and digits of one line share the baseline and the size") {
        const std::vector<Placed> placed = draw("BEST 1234 M", center, 6.0F);
        REQUIRE(placed.size() == 9);
        for (const Placed& glyph : placed) {
            CHECK(glyph.y == placed[0].y);
            CHECK(glyph.scale == 6.0F);
        }
    }
}
