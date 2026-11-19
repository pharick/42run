// engine/primitives: hand-built mesh data that needs no asset file. unitCube() is the wireframe
// box the debug overlay draws; these checks pin its geometry so a later tweak cannot flip a
// winding or move a corner unnoticed.
#include "engine/data/mesh_data.hpp"
#include "engine/data/primitives.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/math/vec.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

using fakegl::g;

namespace {

bool isCorner(float v) {
    return v == 0.0F || v == 1.0F;
}

} // namespace

TEST_CASE("unitCube is the [0,1]^3 box: 8 corners, 12 triangles", "[engine][primitives]") {
    const engine::MeshData cube = engine::unitCube();

    REQUIRE(cube.vertices.size() == 8);
    REQUIRE(cube.indices.size() == 36);
    CHECK(cube.boundsMin == math::Vec3(0.0F, 0.0F, 0.0F));
    CHECK(cube.boundsMax == math::Vec3(1.0F, 1.0F, 1.0F));

    SECTION("every vertex is a distinct corner with an outward unit normal") {
        std::set<std::array<float, 3>> seen;
        const math::Vec3 center(0.5F, 0.5F, 0.5F);
        for (const engine::Vertex& v : cube.vertices) {
            CHECK(isCorner(v.position.x));
            CHECK(isCorner(v.position.y));
            CHECK(isCorner(v.position.z));
            seen.insert({v.position.x, v.position.y, v.position.z});
            CHECK_THAT(math::length(v.normal), Catch::Matchers::WithinAbs(1.0, 1e-6));
            CHECK(math::dot(v.normal, v.position - center) > 0.0F);
            CHECK(v.uv == math::Vec2(0.0F, 0.0F));
        }
        CHECK(seen.size() == 8);
    }

    SECTION("indices are in range and every corner is used") {
        std::set<std::uint32_t> used;
        for (const std::uint32_t i : cube.indices) {
            CHECK(i < 8);
            used.insert(i);
        }
        CHECK(used.size() == 8);
    }

    SECTION("each triangle is counter-clockwise seen from outside") {
        const math::Vec3 center(0.5F, 0.5F, 0.5F);
        for (std::size_t t = 0; t < cube.indices.size(); t += 3) {
            INFO("triangle " << t / 3);
            const math::Vec3 a = cube.vertices[cube.indices[t]].position;
            const math::Vec3 b = cube.vertices[cube.indices[t + 1]].position;
            const math::Vec3 c = cube.vertices[cube.indices[t + 2]].position;
            const math::Vec3 faceNormal = math::cross(b - a, c - a);
            // Non-degenerate (half a unit face) and facing away from the center.
            CHECK_THAT(math::length(faceNormal), Catch::Matchers::WithinAbs(1.0, 1e-6));
            CHECK(math::dot(faceNormal, a - center) > 0.0F);
        }
    }

    SECTION("two triangles per axis-aligned face") {
        // A face is identified by the axis every vertex of the triangle shares and its value.
        std::set<std::array<float, 2>> faces; // {axis, value}
        for (std::size_t t = 0; t < cube.indices.size(); t += 3) {
            const math::Vec3 a = cube.vertices[cube.indices[t]].position;
            const math::Vec3 b = cube.vertices[cube.indices[t + 1]].position;
            const math::Vec3 c = cube.vertices[cube.indices[t + 2]].position;
            if (a.x == b.x && b.x == c.x) {
                faces.insert({0.0F, a.x});
            } else if (a.y == b.y && b.y == c.y) {
                faces.insert({1.0F, a.y});
            } else {
                REQUIRE((a.z == b.z && b.z == c.z));
                faces.insert({2.0F, a.z});
            }
        }
        CHECK(faces.size() == 6);
    }
}

TEST_CASE("unitCube uploads like any other MeshData", "[engine][primitives]") {
    fakegl::install();
    const engine::Mesh mesh(engine::unitCube());
    CHECK(mesh.indexCount() == 36);
    CHECK(g.liveVaos.contains(mesh.vao()));
}

// ------------------------------------------------------------------ M4.11: the sky's triangle
TEST_CASE("fullScreenTriangle covers clip space with one counter-clockwise triangle",
          "[engine][primitives]") {
    const engine::MeshData tri = engine::fullScreenTriangle();
    REQUIRE(tri.vertices.size() == 3);
    REQUIRE(tri.indices == std::vector<std::uint32_t>{0, 1, 2});
    CHECK(tri.triangleCount() == 1);

    // Clip space, no matrix: the corners at 3 lie off screen, so the visible part has no seam.
    const math::Vec3 a = tri.vertices[0].position;
    const math::Vec3 b = tri.vertices[1].position;
    const math::Vec3 c = tri.vertices[2].position;
    CHECK(a == math::Vec3(-1.0F, -1.0F, 0.0F));
    CHECK(b == math::Vec3(3.0F, -1.0F, 0.0F));
    CHECK(c == math::Vec3(-1.0F, 3.0F, 0.0F));
    // Counter-clockwise seen from +z: it survives back-face culling with the default winding.
    CHECK(math::cross(b - a, c - a).z > 0.0F);

    SECTION("every corner of the screen is inside it") {
        // Barycentric coordinates of the four screen corners and the center: all within [0, 1].
        const float area = math::cross(b - a, c - a).z;
        for (const math::Vec3 p : {math::Vec3(-1.0F, -1.0F, 0.0F), math::Vec3(1.0F, -1.0F, 0.0F),
                                   math::Vec3(-1.0F, 1.0F, 0.0F), math::Vec3(1.0F, 1.0F, 0.0F),
                                   math::Vec3(0.0F, 0.0F, 0.0F)}) {
            const float wa = math::cross(b - p, c - p).z / area;
            const float wb = math::cross(c - p, a - p).z / area;
            const float wc = math::cross(a - p, b - p).z / area;
            INFO("corner " << p.x << ", " << p.y);
            CHECK(wa >= -1e-6F);
            CHECK(wb >= -1e-6F);
            CHECK(wc >= -1e-6F);
            CHECK_THAT(wa + wb + wc, Catch::Matchers::WithinAbs(1.0, 1e-5));
        }
    }
    SECTION("the uv runs 0 to 1 across the screen, for a pass that samples a texture") {
        // uv = (position.xy + 1) / 2 at every vertex, so it is at every pixel: the bottom-left
        // of the screen is (0, 0) and the top-right (1, 1), with the off-screen corners at 2.
        for (const engine::Vertex& v : tri.vertices) {
            CHECK(v.uv.x == (v.position.x + 1.0F) * 0.5F);
            CHECK(v.uv.y == (v.position.y + 1.0F) * 0.5F);
            CHECK(v.normal == math::Vec3(0.0F, 0.0F, 1.0F));
        }
    }
}

// ------------------------------------------------------------------ M4.17a: the interface's quad
TEST_CASE("unitQuad is the square from (0,0) to (1,1), counter-clockwise seen from +z",
          "[engine][primitives]") {
    const engine::MeshData quad = engine::unitQuad();
    REQUIRE(quad.vertices.size() == 4);
    REQUIRE(quad.indices.size() == 6);
    CHECK(quad.triangleCount() == 2);
    CHECK(quad.blendedIndexCount == 0);

    SECTION("the four corners of the unit square, each once, in the z = 0 plane") {
        std::set<std::array<float, 2>> corners;
        for (const engine::Vertex& v : quad.vertices) {
            CHECK(isCorner(v.position.x));
            CHECK(isCorner(v.position.y));
            CHECK(v.position.z == 0.0F);
            corners.insert({v.position.x, v.position.y});
        }
        CHECK(corners.size() == 4);
        CHECK(quad.boundsMin == math::Vec3(0.0F, 0.0F, 0.0F));
        CHECK(quad.boundsMax == math::Vec3(1.0F, 1.0F, 0.0F));
    }
    SECTION("both triangles face +z, so they survive back-face culling in the interface pass") {
        // The interface pass keeps culling on and looks down -z: a clockwise triangle would
        // vanish without an error.
        float area = 0.0F;
        for (std::size_t i = 0; i < quad.indices.size(); i += 3) {
            const math::Vec3 a = quad.vertices[quad.indices[i]].position;
            const math::Vec3 b = quad.vertices[quad.indices[i + 1]].position;
            const math::Vec3 c = quad.vertices[quad.indices[i + 2]].position;
            const float doubled = math::cross(b - a, c - a).z;
            CHECK(doubled > 0.0F);
            area += doubled / 2.0F;
        }
        // Two halves that tile the square: no overlap, no hole.
        CHECK_THAT(area, Catch::Matchers::WithinAbs(1.0, 1e-6));
        const std::set<std::uint32_t> used(quad.indices.begin(), quad.indices.end());
        CHECK(used == std::set<std::uint32_t>{0, 1, 2, 3});
    }
    SECTION("uv equals the position and the normals point along +z") {
        // ui.vert reads the position alone today; the uv is there for the textured quads of
        // M4.17b and M4.18a, with (0, 0) at the bottom-left like the position.
        for (const engine::Vertex& v : quad.vertices) {
            CHECK(v.uv.x == v.position.x);
            CHECK(v.uv.y == v.position.y);
            CHECK(v.normal == math::Vec3(0.0F, 0.0F, 1.0F));
        }
    }
    SECTION("it uploads like any other MeshData") {
        fakegl::install();
        const engine::Mesh mesh(engine::unitQuad());
        CHECK(mesh.indexCount() == 6);
        CHECK(g.liveVaos.contains(mesh.vao()));
    }
}
