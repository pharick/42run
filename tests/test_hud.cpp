// M2.8: the distance meter. The glyph meshes from tools/digits.py (assets/hud/), game::Hud's
// loading and right-aligned layout on the 100-unit canvas. Mesh creation goes through a fake GL
// table; the submit path through the renderer is covered in test_game.

#include "engine/gl/gl.hpp"
#include "engine/math/vec.hpp"
#include "engine/obj.hpp"
#include "game/hud.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace fs = std::filesystem;
using game::Hud;

namespace {

// ------------------------------------------------------------------ fake GL for Mesh
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
GLuint g_nextId = 1;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

void APIENTRY fakeGenIds(GLsizei n, GLuint* ids) {
    for (GLsizei i = 0; i < n; ++i) {
        ids[i] = g_nextId++;
    }
}
void APIENTRY fakeDeleteIds(GLsizei /*n*/, const GLuint* /*ids*/) {}
void APIENTRY fakeBindVertexArray(GLuint /*vao*/) {}
void APIENTRY fakeBindBuffer(GLenum /*target*/, GLuint /*id*/) {}
void APIENTRY fakeBufferData(GLenum /*t*/, GLsizeiptr /*size*/, const void* /*d*/, GLenum /*u*/) {}
void APIENTRY fakeVertexAttribPointer(GLuint /*i*/, GLint /*s*/, GLenum /*t*/, GLboolean /*n*/,
                                      GLsizei /*stride*/, const void* /*p*/) {}
void APIENTRY fakeEnableVertexAttribArray(GLuint /*i*/) {}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR;
}

void installFakeGl() {
    g_nextId = 1;
    gl::GenVertexArrays = &fakeGenIds;
    gl::BindVertexArray = &fakeBindVertexArray;
    gl::GenBuffers = &fakeGenIds;
    gl::BindBuffer = &fakeBindBuffer;
    gl::BufferData = &fakeBufferData;
    gl::VertexAttribPointer = &fakeVertexAttribPointer;
    gl::EnableVertexAttribArray = &fakeEnableVertexAttribArray;
    gl::DeleteBuffers = &fakeDeleteIds;
    gl::DeleteVertexArrays = &fakeDeleteIds;
    gl::GetError = &fakeGetError;
}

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
    installFakeGl();
    CHECK(Hud::load(platform::fs::assetRoot()).has_value());
    CHECK_FALSE(Hud::load(fs::path(platform::fs::assetRoot()) / "does_not_exist").has_value());
    STATIC_CHECK(Hud::kGlyphHeight > 0.0F);
    STATIC_CHECK(Hud::kAdvance > 0.0F);
    STATIC_CHECK(Hud::kMargin >= 0.0F);
    STATIC_CHECK(Hud::kMaxDigits >= 6); // 999 999 m is a 35-hour run at 8 m/s
}

// ------------------------------------------------------------------ layout
TEST_CASE("Hud::layout right-aligns '<meters> m' in the top-right corner", "[game][hud][assets]") {
    constexpr float kWidth = 177.78F; // 16:9 canvas
    std::array<math::Vec2, Hud::kMaxDigits + 1> origins{};

    SECTION("glyph counts") {
        CHECK(Hud::layout(kWidth, 0.0F, origins) == 2);   // "0 m"
        CHECK(Hud::layout(kWidth, 7.9F, origins) == 2);   // truncates, "7 m"
        CHECK(Hud::layout(kWidth, 480.0F, origins) == 4); // "480 m"
        CHECK(Hud::layout(kWidth, 12345.0F, origins) == 6);
        CHECK(Hud::layout(kWidth, -3.0F, origins) == 2);                     // clamps to "0 m"
        CHECK(Hud::layout(kWidth, 1.0e12F, origins) == Hud::kMaxDigits + 1); // all nines
    }
    SECTION("positions: the 'm' sits at the anchor, digits march left by the advance") {
        const int n = Hud::layout(kWidth, 480.0F, origins);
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
        const int n1 = Hud::layout(kWidth, 480.0F, origins);
        const float x1 = origins[0].x;
        std::array<math::Vec2, Hud::kMaxDigits + 1> wide{};
        const int n2 = Hud::layout(2.0F * kWidth, 480.0F, wide);
        CHECK(n1 == n2);
        CHECK_THAT(wide[0].x - x1, Catch::Matchers::WithinAbs(static_cast<double>(kWidth), 1e-3));
        CHECK(wide[0].y == origins[0].y);
    }
    SECTION("the longest value still fits a 4:3 canvas") {
        std::array<math::Vec2, Hud::kMaxDigits + 1> tight{};
        const int n = Hud::layout(133.33F, 1.0e12F, tight);
        CHECK(tight[static_cast<std::size_t>(n - 1)].x >= 0.0F);
    }
}
