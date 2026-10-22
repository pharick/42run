// M1.5: the OBJ parser (engine::parseObj / loadObj) on inline snippets and on the kit, and
// engine::Mesh through a fake GL table (upload sizes, interleaved layout, draw, ownership).

#include "engine/gl/gl.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh/mesh.hpp"
#include "engine/mesh/obj.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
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

namespace Catch {
template <>
struct StringMaker<Vec3> {
    static std::string convert(const Vec3& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ", " << v.z << ")";
        return out.str();
    }
};
template <>
struct StringMaker<Vec2> {
    static std::string convert(const Vec2& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ")";
        return out.str();
    }
};
} // namespace Catch

namespace {

constexpr Vec3 v3(float x, float y, float z) noexcept {
    return {.x = x, .y = y, .z = z};
}
constexpr Vec2 v2(float x, float y) noexcept {
    return {.x = x, .y = y};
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

class CaptureStderr {
public:
    CaptureStderr() : old_(std::cerr.rdbuf(buffer_.rdbuf())) {}
    ~CaptureStderr() { std::cerr.rdbuf(old_); }
    CaptureStderr(const CaptureStderr&) = delete;
    CaptureStderr& operator=(const CaptureStderr&) = delete;
    CaptureStderr(CaptureStderr&&) = delete;
    CaptureStderr& operator=(CaptureStderr&&) = delete;
    [[nodiscard]] std::string str() const { return buffer_.str(); }

private:
    std::ostringstream buffer_;
    std::streambuf* old_;
};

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
    struct Draw {
        GLenum mode;
        GLsizei count;
        GLenum type;
        const void* indices;
        GLuint vao;
    };
    std::vector<Draw> draws;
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
void APIENTRY fakeDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    g.draws.push_back(
        {.mode = mode, .count = count, .type = type, .indices = indices, .vao = g.boundVao});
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
    gl::DrawElements = &fakeDrawElements;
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

        // Flat, axis-aligned, unit normals; uvs only at the two swatch centres the file lists.
        for (const Vertex& v : m.vertices) {
            CHECK(std::fabs(math::length(v.normal) - 1.0F) < 1e-5F);
            CHECK((v.uv == v2(0.8125F, 0.91667F) || v.uv == v2(0.3125F, 0.91667F)));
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
        CHECK(files >= 40); // 46 in kit v0.2
    }

    SECTION("missing file") {
        const CaptureStderr err;
        CHECK_FALSE(engine::loadObj(root / "models" / "does_not_exist.obj").has_value());
        CHECK(contains(err.str(), "does_not_exist.obj"));
    }
}

// ------------------------------------------------------------------ Mesh through the fake GL
TEST_CASE("Mesh uploads the interleaved layout and draws with the EBO", "[engine][mesh]") {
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

        mesh.draw();
        REQUIRE(g.draws.size() == 1);
        CHECK(g.draws[0].mode == GL_TRIANGLES);
        CHECK(g.draws[0].count == 6);
        CHECK(g.draws[0].type == GL_UNSIGNED_INT);
        CHECK(g.draws[0].indices == nullptr); // offset 0 into the bound EBO
        CHECK(g.draws[0].vao == mesh.vao());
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
