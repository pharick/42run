// M1.5: the OBJ parser (engine::parseObj / loadObj) on inline snippets and on the kit, and
// engine::Mesh through a fake GL table (upload sizes, interleaved layout, draw, ownership).
// M4.12: the blended tail the parser marks after `usemtl glass`.

#include "engine/data/mesh_data.hpp"
#include "engine/data/obj.hpp"
#include "engine/gl/gl.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/math/vec.hpp"
#include "platform/fs/fs.hpp"
#include "support/approx.hpp" // IWYU pragma: keep (the Vec2 and Vec3 printers for Catch)
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::Mesh;
using engine::MeshData;
using engine::Vertex;
using math::Vec2;
using math::Vec3;

namespace {

constexpr Vec3 v3(float x, float y, float z) noexcept {
    return Vec3(x, y, z);
}
constexpr Vec2 v2(float x, float y) noexcept {
    return Vec2(x, y);
}

bool contains(const std::string& haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

// parseObj or a failed test; the abort keeps clang-tidy's optional-access analysis satisfied.
MeshData parsed(std::string_view text, std::string_view name = "inline.obj") {
    auto mesh = engine::parseObj(text, name);
    REQUIRE(mesh.has_value());
    if (!mesh.has_value()) {
        std::abort();
    }
    return *mesh;
}

// Two triangles forming a quad: four corners, two of them shared between the triangles.
constexpr std::string_view kQuad = "# comment line\n"
                                   "mtllib palette.mtl\n"
                                   "o quad\n"
                                   "v 0 0 0\n"
                                   "v 1 0 0\n"
                                   "v 1 1 0\n"
                                   "v 0 1 0\n"
                                   "vt 0 0\n"
                                   "vt 1 0\n"
                                   "vt 1 1\n"
                                   "vt 0 1\n"
                                   "vn 0 0 1\n"
                                   "s off\n"
                                   "usemtl palette\n"
                                   "f 1/1/1 2/2/1 3/3/1\n"
                                   "f 1/1/1 3/3/1 4/4/1\n";

// ------------------------------------------------------------------ fake GL for Mesh
struct AttribCall {
    GLuint index;
    GLint size;
    GLenum type;
    GLboolean normalized;
    GLsizei stride;
    std::uintptr_t offset;
};

struct FakeGl {
    GLuint nextId{1};
    GLuint boundVao{0};
    std::map<GLenum, GLuint> boundBuffer; // target -> buffer
    std::set<GLuint> liveVaos;
    std::set<GLuint> liveBuffers;
    std::map<GLuint, std::vector<std::byte>> uploads; // buffer -> bytes of the last BufferData
    std::map<GLuint, GLenum> uploadUsage;
    GLuint vaoBoundAtEboBind{0};
    GLuint vaoBoundAtVbo{0};
    std::vector<AttribCall> attribs;
    std::set<GLuint> enabledAttribs;
};

// Test fixture, reset by installFakeGl(). Two suppressions, one per line, so clang-format
// cannot wrap a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

constexpr GLsizei kVertexStride = static_cast<GLsizei>(sizeof(Vertex)); // 32 bytes, interleaved

void APIENTRY fakeGenVertexArrays(GLsizei n, GLuint* arrays) {
    for (GLsizei i = 0; i < n; ++i) {
        arrays[i] = g.nextId++;
        g.liveVaos.insert(arrays[i]);
    }
}
void APIENTRY fakeBindVertexArray(GLuint array) {
    g.boundVao = array;
}
void APIENTRY fakeGenBuffers(GLsizei n, GLuint* buffers) {
    for (GLsizei i = 0; i < n; ++i) {
        buffers[i] = g.nextId++;
        g.liveBuffers.insert(buffers[i]);
    }
}
void APIENTRY fakeBindBuffer(GLenum target, GLuint buffer) {
    g.boundBuffer[target] = buffer;
    if (target == GL_ELEMENT_ARRAY_BUFFER) {
        g.vaoBoundAtEboBind = g.boundVao;
    } else if (target == GL_ARRAY_BUFFER) {
        g.vaoBoundAtVbo = g.boundVao;
    }
}
void APIENTRY fakeBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    const GLuint buffer = g.boundBuffer[target];
    REQUIRE(buffer != 0);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (size > 0) {
        std::memcpy(bytes.data(), data, bytes.size());
    }
    g.uploads[buffer] = std::move(bytes);
    g.uploadUsage[buffer] = usage;
}
void APIENTRY fakeVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized,
                                      GLsizei stride, const void* pointer) {
    g.attribs.push_back({.index = index,
                         .size = size,
                         .type = type,
                         .normalized = normalized,
                         .stride = stride,
                         .offset = reinterpret_cast<std::uintptr_t>(pointer)});
}
void APIENTRY fakeEnableVertexAttribArray(GLuint index) {
    g.enabledAttribs.insert(index);
}
void APIENTRY fakeDeleteBuffers(GLsizei n, const GLuint* buffers) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveBuffers.erase(buffers[i]);
    }
}
void APIENTRY fakeDeleteVertexArrays(GLsizei n, const GLuint* arrays) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveVaos.erase(arrays[i]);
    }
}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR;
}

void installFakeGl() {
    g = FakeGl{};
    gl::GenVertexArrays = &fakeGenVertexArrays;
    gl::BindVertexArray = &fakeBindVertexArray;
    gl::GenBuffers = &fakeGenBuffers;
    gl::BindBuffer = &fakeBindBuffer;
    gl::BufferData = &fakeBufferData;
    gl::VertexAttribPointer = &fakeVertexAttribPointer;
    gl::EnableVertexAttribArray = &fakeEnableVertexAttribArray;
    gl::DeleteBuffers = &fakeDeleteBuffers;
    gl::DeleteVertexArrays = &fakeDeleteVertexArrays;
    gl::GetError = &fakeGetError;
}

} // namespace

// ------------------------------------------------------------------ parser: inline snippets
TEST_CASE("parseObj builds unique vertices and an index buffer", "[engine][obj]") {
    const MeshData m = parsed(kQuad);

    // Four distinct (v/vt/vn) corners, six indices, the two shared corners reused.
    REQUIRE(m.vertices.size() == 4);
    REQUIRE(m.indices.size() == 6);
    CHECK(m.triangleCount() == 2);
    CHECK(m.indices == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});

    // Vertices are in first-use order and assembled from the three lists (1-based in the file).
    CHECK(m.vertices[0].position == v3(0.0F, 0.0F, 0.0F));
    CHECK(m.vertices[1].position == v3(1.0F, 0.0F, 0.0F));
    CHECK(m.vertices[2].position == v3(1.0F, 1.0F, 0.0F));
    CHECK(m.vertices[3].position == v3(0.0F, 1.0F, 0.0F));
    CHECK(m.vertices[1].uv == v2(1.0F, 0.0F));
    CHECK(m.vertices[3].uv == v2(0.0F, 1.0F));
    for (const Vertex& v : m.vertices) {
        CHECK(v.normal == v3(0.0F, 0.0F, 1.0F));
    }

    CHECK(m.boundsMin == v3(0.0F, 0.0F, 0.0F));
    CHECK(m.boundsMax == v3(1.0F, 1.0F, 0.0F));
}

TEST_CASE("parseObj splits a position that is used with different normals", "[engine][obj]") {
    // One shared edge (positions 1 and 3), each triangle with its own normal: no corner is shared.
    const MeshData m = parsed("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
                              "vt 0.5 0.5\n"
                              "vn 0 0 1\nvn 0 1 0\n"
                              "f 1/1/1 2/1/1 3/1/1\n"
                              "f 1/1/2 3/1/2 4/1/2\n");
    CHECK(m.vertices.size() == 6);
    CHECK(m.indices == std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5});
    CHECK(m.vertices[0].position == m.vertices[3].position);
    CHECK(m.vertices[0].normal != m.vertices[3].normal);
}

TEST_CASE("parseObj accepts CRLF, blank lines and extra whitespace", "[engine][obj]") {
    const MeshData lf = parsed(kQuad);
    std::string crlf;
    for (const char c : kQuad) {
        if (c == '\n') {
            crlf += "\r\n\r\n"; // every line followed by a blank one
        } else {
            crlf += c;
        }
    }
    crlf.insert(0, "\r\n   \r\n");
    const MeshData m = parsed(crlf, "crlf.obj");
    CHECK(m.vertices == lf.vertices);
    CHECK(m.indices == lf.indices);

    const MeshData spaced = parsed("v  0   0 0\nv\t1 0 0 \nv 1 1 0\n"
                                   "vt 0 0\nvn 0 0 1\n"
                                   "f   1/1/1  2/1/1   3/1/1   \n");
    CHECK(spaced.vertices.size() == 3);
}

TEST_CASE("parseObj rejects malformed input with the line number", "[engine][obj]") {
    const CaptureStderr err;

    SECTION("quad face: triangles only") {
        const std::string text = std::string(kQuad) + "\nf 1/1/1 2/2/1 3/3/1 4/4/1\n";
        CHECK_FALSE(engine::parseObj(text, "quad.obj").has_value());
        INFO(err.str());
        CHECK(contains(err.str(), "quad.obj"));
        CHECK(contains(err.str(), "18")); // kQuad has 16 lines, then a blank one
    }
    SECTION("index out of range") {
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvt 0 0\nvn 0 0 1\nf 1/1/1 2/1/1 1/1/1\n", "oob.obj")
                        .has_value());
        CHECK(contains(err.str(), "4"));
    }
    SECTION("index zero and negative (relative) indices") {
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvt 0 0\nvn 0 0 1\nf 0/1/1 1/1/1 1/1/1\n", "zero.obj")
                        .has_value());
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvt 0 0\nvn 0 0 1\nf -1/1/1 1/1/1 1/1/1\n", "neg.obj")
                        .has_value());
    }
    SECTION("corner without texcoord or normal") {
        // The kit always writes v/vt/vn; anything less is rejected rather than guessed.
        CHECK_FALSE(
            engine::parseObj("v 0 0 0\nvn 0 0 1\nf 1//1 1//1 1//1\n", "nouv.obj").has_value());
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvt 0 0\nf 1/1 1/1 1/1\n", "non.obj").has_value());
    }
    SECTION("non-numeric component") {
        CHECK_FALSE(engine::parseObj("v 0 zero 0\n", "nan.obj").has_value());
        CHECK(contains(err.str(), "1"));
        CHECK_FALSE(engine::parseObj("v 0 0\n", "short.obj").has_value()); // only two numbers
    }
    SECTION("no faces at all") {
        CHECK_FALSE(engine::parseObj("", "empty.obj").has_value());
        CHECK_FALSE(engine::parseObj("v 0 0 0\nv 1 0 0\nv 0 1 0\n", "points.obj").has_value());
        // About the whole file, so no line is named: it used to carry the last line's number.
        CHECK(err.str() == "empty.obj: no faces\npoints.obj: no faces\n");
    }
    SECTION("a component that is not a finite number") {
        CHECK_FALSE(engine::parseObj("v 0 inf 0\n", "inf.obj").has_value());
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvn nan 0 1\n", "nan.obj").has_value());
        CHECK_FALSE(engine::parseObj("v 0 0 0\nvt 0 -inf\n", "uv.obj").has_value());
        CHECK(contains(err.str(), "inf.obj:1:"));
        CHECK(contains(err.str(), "nan.obj:2:"));
        CHECK(contains(err.str(), "uv.obj:2:"));
    }
}

// ------------------------------------------------------------------ parser: the blended range
// M4.12: faces after `usemtl glass` are the blended tail of the index buffer.
TEST_CASE("parseObj counts the indices after 'usemtl glass' as the blended tail", "[engine][obj]") {
    // kQuad's two triangles, the second moved behind a material line.
    const std::string head = std::string(kQuad.substr(0, kQuad.find("usemtl palette\n")));
    const std::string first = "f 1/1/1 2/2/1 3/3/1\n";
    const std::string second = "f 1/1/1 3/3/1 4/4/1\n";

    SECTION("no material line, or only an opaque one: the whole mesh is opaque") {
        CHECK(parsed(head + first + second).blendedIndexCount == 0);
        CHECK(parsed(std::string(kQuad)).blendedIndexCount == 0);
    }
    SECTION("the faces after the line are blended, the ones before it are not") {
        const MeshData m = parsed(head + "usemtl palette\n" + first + "usemtl glass\n" + second);
        CHECK(m.indices.size() == 6);
        CHECK(m.blendedIndexCount == 3);
        // The index buffer keeps the file's face order, so the tail is the second triangle.
        const MeshData plain = parsed(std::string(kQuad));
        CHECK(m.indices == plain.indices);
        CHECK(m.vertices == plain.vertices);
    }
    SECTION("the name is the engine's constant") {
        CHECK(engine::kBlendedMaterial == "glass");
        // Another material's name that only starts or ends alike is opaque.
        CHECK(parsed(head + first + "usemtl glass_frame\n" + second).blendedIndexCount == 0);
        CHECK(parsed(head + first + "usemtl Glass\n" + second).blendedIndexCount == 0);
    }
    SECTION("a mesh can be all glass, or have a glass line and no face after it") {
        CHECK(parsed(head + "usemtl glass\n" + first + second).blendedIndexCount == 6);
        CHECK(parsed(head + first + second + "usemtl glass\n").blendedIndexCount == 0);
    }
    SECTION("a repeated glass line keeps the first start") {
        const MeshData m = parsed(head + "usemtl glass\n" + first + "usemtl glass\n" + second);
        CHECK(m.blendedIndexCount == 6);
    }
    SECTION("an opaque material after it is an error on that line: the tail must be one range") {
        const CaptureStderr err;
        const std::string text =
            head + first + "usemtl glass\n" + second + "usemtl palette\n" + first;
        CHECK_FALSE(engine::parseObj(text, "mixed.obj").has_value());
        INFO(err.str());
        // head is 13 lines, then a face, the glass line and a face: the offender is line 17.
        CHECK(err.str() == "mixed.obj:17: opaque faces after 'usemtl glass'\n");
    }
    SECTION("a material line without a name is an error") {
        const CaptureStderr err;
        CHECK_FALSE(engine::parseObj(head + "usemtl\n" + first, "noname.obj").has_value());
        CHECK(err.str() == "noname.obj:14: bad material\n");
    }
}

// ------------------------------------------------------------------ parser: the kit on disk
TEST_CASE("loadObj reads the kit", "[engine][obj][assets]") {
    const fs::path root = platform::fs::assetRoot();

    SECTION("desk.obj: the numbers from PLAN.md and kit.json") {
        const auto desk = engine::loadObj(root / "models" / "desk.obj");
        REQUIRE(desk.has_value());
        const MeshData m = desk.value_or(MeshData{});

        // 32 positions x flat normals -> 96 GPU vertices; 48 triangles -> 144 indices.
        CHECK(m.vertices.size() == 96);
        CHECK(m.indices.size() == 144);
        CHECK(m.triangleCount() == 48);
        for (const std::uint32_t i : m.indices) {
            CHECK(i < m.vertices.size());
        }

        // kit.json: bounds_min [-0.8, 0, -0.4], bounds_max [0.8, 0.75, 0.4]
        CHECK(m.boundsMin == v3(-0.8F, 0.0F, -0.4F));
        CHECK(m.boundsMax == v3(0.8F, 0.75F, 0.4F));

        // Flat, axis-aligned, unit normals; uvs only at the two swatch centers the file lists:
        // sign_white for the top (the cluster's white desks, M3.11) and charcoal for the legs.
        for (const Vertex& v : m.vertices) {
            CHECK(std::fabs(math::length(v.normal) - 1.0F) < 1e-5F);
            CHECK((v.uv == v2(0.9375F, 0.58333F) || v.uv == v2(0.3125F, 0.91667F)));
        }
    }

    SECTION("every kit mesh loads and indexes within its vertex array") {
        int files = 0;
        for (const auto& entry : fs::directory_iterator(root / "models")) {
            if (entry.path().extension() != ".obj") {
                continue;
            }
            ++files;
            INFO(entry.path().filename().string());
            const auto mesh = engine::loadObj(entry.path());
            REQUIRE(mesh.has_value());
            const MeshData m = mesh.value_or(MeshData{});
            CHECK(m.triangleCount() > 0);
            CHECK(m.indices.size() == m.triangleCount() * 3);
            std::uint32_t maxIndex = 0;
            for (const std::uint32_t i : m.indices) {
                maxIndex = std::max(maxIndex, i);
            }
            CHECK(maxIndex < m.vertices.size());
        }
        CHECK(files >= 80); // 80 since the campus kit (M3.10)
    }

    SECTION("the blended tail is the glass faces, in the six meshes that have them") {
        // tools/kit_core.py writes the faces of an OPACITY swatch last, after `usemtl glass`. The
        // glass swatch sits at column 2, row 4 of the 8 x 6 palette: uv (0.3125, 0.25).
        const Vec2 glassUv = v2(0.3125F, 0.25F);
        std::map<std::string, std::size_t> blended;
        for (const auto& entry : fs::directory_iterator(root / "models")) {
            if (entry.path().extension() != ".obj") {
                continue;
            }
            INFO(entry.path().filename().string());
            const auto mesh = engine::loadObj(entry.path());
            REQUIRE(mesh.has_value());
            const MeshData m = mesh.value_or(MeshData{});
            REQUIRE(m.blendedIndexCount <= m.indices.size());
            CHECK(m.blendedIndexCount % 3 == 0);
            const std::size_t opaque = m.indices.size() - m.blendedIndexCount;
            bool split = true; // every corner before the tail is not glass, every one in it is
            for (std::size_t i = 0; i < m.indices.size(); ++i) {
                const bool glass = m.vertices[m.indices[i]].uv == glassUv;
                split = split && glass == (i >= opaque);
            }
            CHECK(split);
            if (m.blendedIndexCount > 0) {
                blended[entry.path().stem().string()] = m.blendedIndexCount;
            }
        }
        // One pane (a box, 12 triangles) in the glass wall, the window wall and the railing, two
        // flaps in the gate (the obstacle and its speed_gate scenery twin), and the skybridge
        // roof's six arched panels, each a quad seen from below and one above (24 triangles).
        const std::map<std::string, std::size_t> expected{{"bridge_roof", 72}, {"railing", 36},
                                                          {"speed_gate", 72},  {"turnstile", 72},
                                                          {"wall_glass", 36},  {"wall_window", 36}};
        CHECK(blended == expected);
    }

    SECTION("missing file") {
        const CaptureStderr err;
        CHECK_FALSE(engine::loadObj(root / "models" / "does_not_exist.obj").has_value());
        CHECK(contains(err.str(), "does_not_exist.obj"));
    }
}

// ------------------------------------------------------------------ Mesh through the fake GL
TEST_CASE("Mesh uploads the interleaved layout and exposes vao/indexCount", "[engine][mesh]") {
    installFakeGl();
    const MeshData data = parsed(kQuad);

    {
        const Mesh mesh(data);
        REQUIRE(mesh.vao() != 0);
        CHECK(mesh.indexCount() == 6);
        CHECK(g.liveVaos == std::set<GLuint>{mesh.vao()});
        CHECK(g.liveBuffers.size() == 2);
        CHECK(g.boundVao == 0); // left unbound after setup

        // The element buffer binding is VAO state: it must be bound while the VAO is.
        CHECK(g.vaoBoundAtEboBind == mesh.vao());
        CHECK(g.vaoBoundAtVbo == mesh.vao());

        // Byte-exact uploads of the vertex structs and the 32-bit indices.
        const GLuint vbo = g.boundBuffer[GL_ARRAY_BUFFER];
        const GLuint ebo = g.boundBuffer[GL_ELEMENT_ARRAY_BUFFER];
        REQUIRE(g.uploads[vbo].size() == data.vertices.size() * sizeof(Vertex));
        CHECK(std::memcmp(g.uploads[vbo].data(), data.vertices.data(), g.uploads[vbo].size()) == 0);
        REQUIRE(g.uploads[ebo].size() == data.indices.size() * sizeof(std::uint32_t));
        CHECK(std::memcmp(g.uploads[ebo].data(), data.indices.data(), g.uploads[ebo].size()) == 0);
        CHECK(g.uploadUsage[vbo] == GL_STATIC_DRAW);

        // Three attributes: position, normal, uv; stride = sizeof(Vertex), offsets from the struct.
        REQUIRE(g.attribs.size() == 3);
        for (const AttribCall& a : g.attribs) {
            CHECK(a.type == GL_FLOAT);
            CHECK(a.normalized == static_cast<GLboolean>(GL_FALSE));
            CHECK(a.stride == kVertexStride);
            CHECK(g.enabledAttribs.contains(a.index));
        }
        CHECK(g.attribs[0].index == Mesh::kPositionLocation);
        CHECK(g.attribs[0].size == 3);
        CHECK(g.attribs[0].offset == offsetof(Vertex, position));
        CHECK(g.attribs[1].index == Mesh::kNormalLocation);
        CHECK(g.attribs[1].size == 3);
        CHECK(g.attribs[1].offset == offsetof(Vertex, normal));
        CHECK(g.attribs[2].index == Mesh::kUvLocation);
        CHECK(g.attribs[2].size == 2);
        CHECK(g.attribs[2].offset == offsetof(Vertex, uv));

        // The renderer binds vao() and draws indexCount() indices itself (no Mesh::draw).
        CHECK(mesh.indexCount() == 6);
        CHECK(g.liveVaos.contains(mesh.vao()));
    }
    CHECK(g.liveVaos.empty()); // destructor released all three objects
    CHECK(g.liveBuffers.empty());
}

TEST_CASE("Mesh owns its GL objects across moves", "[engine][mesh]") {
    installFakeGl();
    const MeshData data = parsed(kQuad);

    Mesh a(data);
    const GLuint vaoA = a.vao();
    Mesh b(std::move(a));
    CHECK(b.vao() == vaoA);
    CHECK(a.vao() == 0); // NOLINT(bugprone-use-after-move): the moved-from state is the point
    CHECK(a.indexCount() == 0); // NOLINT(bugprone-use-after-move)
    CHECK(g.liveVaos == std::set<GLuint>{vaoA});

    Mesh c(data);
    const GLuint vaoC = c.vao();
    CHECK(g.liveVaos == std::set<GLuint>{vaoA, vaoC});
    c = std::move(b); // c's own objects go, c now owns vaoA
    CHECK(c.vao() == vaoA);
    CHECK(g.liveVaos == std::set<GLuint>{vaoA});
    CHECK(g.liveBuffers.size() == 2);
}

// M4.12: the two index ranges the renderer draws in separate passes.
TEST_CASE("Mesh splits its indices into an opaque front and a blended tail",
          "[engine][mesh][assets]") {
    installFakeGl();
    MeshData data = parsed(kQuad);
    REQUIRE(data.indices.size() == 6);

    SECTION("a mesh with no blended indices is all opaque") {
        const Mesh mesh(data);
        CHECK(mesh.indexCount() == 6);
        CHECK(mesh.opaqueIndexCount() == 6);
        CHECK(mesh.blendedIndexCount() == 0);
    }
    SECTION("the tail is MeshData's count, the front is the rest") {
        data.blendedIndexCount = 3;
        const Mesh mesh(data);
        CHECK(mesh.indexCount() == 6);
        CHECK(mesh.opaqueIndexCount() == 3);
        CHECK(mesh.blendedIndexCount() == 3);
    }
    SECTION("a mesh can be all tail") {
        data.blendedIndexCount = 6;
        const Mesh mesh(data);
        CHECK(mesh.opaqueIndexCount() == 0);
        CHECK(mesh.blendedIndexCount() == 6);
    }
    SECTION("both counts travel with a move, and the moved-from mesh draws nothing") {
        data.blendedIndexCount = 3;
        Mesh a(data);
        Mesh b(std::move(a));
        CHECK(b.opaqueIndexCount() == 3);
        CHECK(b.blendedIndexCount() == 3);
        CHECK(a.opaqueIndexCount() == 0);  // NOLINT(bugprone-use-after-move): the point
        CHECK(a.blendedIndexCount() == 0); // NOLINT(bugprone-use-after-move)

        Mesh c(parsed(kQuad)); // all opaque until it is assigned over
        c = std::move(b);
        CHECK(c.indexCount() == 6);
        CHECK(c.opaqueIndexCount() == 3);
        CHECK(c.blendedIndexCount() == 3);
        CHECK(b.opaqueIndexCount() == 0);  // NOLINT(bugprone-use-after-move)
        CHECK(b.blendedIndexCount() == 0); // NOLINT(bugprone-use-after-move)
    }
    SECTION("the kit's glass wall: 216 opaque indices, then the 36 of its pane") {
        const fs::path root = platform::fs::assetRoot();
        const auto loaded = engine::loadObj(root / "models" / "wall_glass.obj");
        REQUIRE(loaded.has_value());
        const Mesh mesh(loaded.value_or(MeshData{}));
        CHECK(mesh.indexCount() == 252);
        CHECK(mesh.opaqueIndexCount() == 216);
        CHECK(mesh.blendedIndexCount() == 36);
    }
}
