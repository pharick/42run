// M2.8: the distance meter. The glyph meshes from tools/digits.py (assets/hud/), game::Hud's
// loading and right-aligned layout on the 100-unit canvas. Mesh creation goes through
// support/fake_gl.hpp; the submit path through the renderer is covered in test_game.

#include "engine/camera.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/vec.hpp"
#include "engine/obj.hpp"
#include "engine/renderer.hpp"
#include "game/hud.hpp"
#include "platform/fs/fs.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace fs = std::filesystem;
using fakegl::g;
using game::Hud;

namespace {

// Triangle counts tools/digits.py prints; the glyph set is the eleven files it writes.
// NOLINTBEGIN(bugprone-throwing-static-initialization)
const std::map<std::string, std::size_t> kTriangles{
    {"digit_0", 12}, {"digit_1", 4},  {"digit_2", 10}, {"digit_3", 10},
    {"digit_4", 8},  {"digit_5", 10}, {"digit_6", 12}, {"digit_7", 6},
    {"digit_8", 14}, {"digit_9", 12}, {"digit_m", 8},
};
// NOLINTEND(bugprone-throwing-static-initialization)

// palette.png is 8 x 6 swatches, `white` at column 4, row 2 (tools/kitgen.py).
constexpr float kWhiteU = (4.0F + 0.5F) / 8.0F;
constexpr float kWhiteV = 1.0F - ((2.0F + 0.5F) / 6.0F);

} // namespace

// ------------------------------------------------------------------ the glyph meshes
TEST_CASE("The HUD glyphs are flat, white, counter-clockwise and inside their cell",
          "[game][hud][assets]") {
    const fs::path dir = fs::path(platform::fs::assetRoot()) / "hud";
    for (const auto& [name, triangles] : kTriangles) {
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
    // Every digit uses the full cell height; 'm' is shorter.
    const engine::MeshData eight =
        engine::loadObj(dir / "digit_8.obj").value_or(engine::MeshData{});
    CHECK_THAT(eight.boundsMax.y, Catch::Matchers::WithinAbs(1.0, 1e-5));
    CHECK_THAT(eight.boundsMax.x, Catch::Matchers::WithinAbs(0.6, 1e-5));
    const engine::MeshData m = engine::loadObj(dir / "digit_m.obj").value_or(engine::MeshData{});
    CHECK(m.boundsMax.y < 0.7F);
}

// ------------------------------------------------------------------ Hud::load
TEST_CASE("Hud::load reads the eleven glyphs", "[game][hud][assets]") {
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
int layoutMeters(float canvasWidth, float meters,
                 std::array<math::Vec2, Hud::kMaxDigits + 1>& origins) {
    std::array<int, Hud::kMaxDigits> digits{};
    const double clamped = std::clamp(static_cast<double>(meters), 0.0, 999'999'999.0);
    const int numDigits = Hud::digitsOf(static_cast<int>(clamped), digits);
    return Hud::layout(canvasWidth, std::span(digits).first(static_cast<std::size_t>(numDigits)),
                       origins);
}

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
    CHECK(elementsFor(0.0F) == 2);                      // "0 m"
    CHECK(elementsFor(7.9F) == 2);                      // "7 m": truncated, never rounded up to 8
    CHECK(elementsFor(480.0F) == 4);                    // "480 m"
    CHECK(elementsFor(-3.0F) == 2);                     // "0 m"
    CHECK(elementsFor(1.0e12F) == Hud::kMaxDigits + 1); // all nines, no overflow
    CHECK(elementsFor(3.0e9F) == Hud::kMaxDigits + 1);  // past INT_MAX as a float: still nines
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
        const int n = layoutMeters(kWidth, 480.0F, origins);
        REQUIRE(n == 4);
        const float top = 100.0F - Hud::kMargin - Hud::kGlyphHeight;
        const float anchor = kWidth - Hud::kMargin - (0.6F * Hud::kGlyphHeight); // m's left edge
        CHECK_THAT(origins[0].x, Catch::Matchers::WithinAbs(static_cast<double>(anchor), 1e-3));
        for (int i = 0; i < n; ++i) {
            INFO("glyph " << i);
            CHECK_THAT(origins[static_cast<std::size_t>(i)].y,
                       Catch::Matchers::WithinAbs(static_cast<double>(top), 1e-3));
            if (i > 0) {
                const float step = origins[static_cast<std::size_t>(i - 1)].x -
                                   origins[static_cast<std::size_t>(i)].x;
                CHECK_THAT(step,
                           Catch::Matchers::WithinAbs(static_cast<double>(Hud::kAdvance), 1e-3));
            }
        }
        // Nothing hangs past the right edge or above the top.
        CHECK(origins[0].x + (0.6F * Hud::kGlyphHeight) <= kWidth + 1e-3F);
        CHECK(top + Hud::kGlyphHeight <= 100.0F + 1e-3F);
    }
    SECTION("a wider canvas only moves the anchor") {
        const int n1 = layoutMeters(kWidth, 480.0F, origins);
        const float x1 = origins[0].x;
        std::array<math::Vec2, Hud::kMaxDigits + 1> wide{};
        const int n2 = layoutMeters(2.0F * kWidth, 480.0F, wide);
        CHECK(n1 == n2);
        CHECK_THAT(wide[0].x - x1, Catch::Matchers::WithinAbs(static_cast<double>(kWidth), 1e-3));
        CHECK(wide[0].y == origins[0].y);
    }
    SECTION("the longest value still fits a 4:3 canvas") {
        std::array<math::Vec2, Hud::kMaxDigits + 1> tight{};
        const int n = layoutMeters(133.33F, 1.0e12F, tight);
        CHECK(tight[static_cast<std::size_t>(n - 1)].x >= 0.0F);
    }
    SECTION("row 1 without the unit: digits only, one row lower, units digit at the anchor") {
        const std::array<int, 3> three{5, 2, 1}; // 125
        const int n = Hud::layout(kWidth, three, origins, 1, false);
        CHECK(n == 3);
        const float top0 = 100.0F - Hud::kMargin - Hud::kGlyphHeight;
        const float top1 = top0 - Hud::kGlyphHeight - Hud::kRowGap;
        const float anchor = kWidth - Hud::kMargin - (0.6F * Hud::kGlyphHeight);
        CHECK_THAT(origins[0].x, Catch::Matchers::WithinAbs(static_cast<double>(anchor), 1e-3));
        for (int i = 0; i < n; ++i) {
            CHECK_THAT(origins[static_cast<std::size_t>(i)].y,
                       Catch::Matchers::WithinAbs(static_cast<double>(top1), 1e-3));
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
        CHECK(elementsFor(-5) == 1);                          // clamps to "0"
        CHECK(elementsFor(2'000'000'000) == Hud::kMaxDigits); // nines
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
