#include "engine/gpu/mesh.hpp"

#include "engine/gl/gl.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace engine {

Mesh::Mesh(const MeshData& data)
    : indexCount_{static_cast<GLsizei>(data.indices.size())},
      blendedIndexCount_{static_cast<GLsizei>(data.blendedIndexCount)} {
    GL_CHECK(gl::GenVertexArrays(1, &vao_));
    GL_CHECK(gl::BindVertexArray(vao_));

    GL_CHECK(gl::GenBuffers(1, &vbo_));
    GL_CHECK(gl::BindBuffer(GL_ARRAY_BUFFER, vbo_));
    GL_CHECK(gl::BufferData(GL_ARRAY_BUFFER,
                            static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                            data.vertices.data(), GL_STATIC_DRAW));

    GL_CHECK(gl::GenBuffers(1, &ebo_));
    GL_CHECK(gl::BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_));
    GL_CHECK(gl::BufferData(GL_ELEMENT_ARRAY_BUFFER,
                            static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)),
                            data.indices.data(), GL_STATIC_DRAW));

    GL_CHECK(gl::VertexAttribPointer(kPositionLocation, 3, GL_FLOAT, GL_FALSE,
                                     static_cast<GLsizei>(sizeof(Vertex)), nullptr));
    GL_CHECK(gl::EnableVertexAttribArray(kPositionLocation));

    GL_CHECK(gl::VertexAttribPointer(kNormalLocation, 3, GL_FLOAT, GL_FALSE,
                                     static_cast<GLsizei>(sizeof(Vertex)),
                                     reinterpret_cast<void*>(offsetof(Vertex, normal))));
    GL_CHECK(gl::EnableVertexAttribArray(kNormalLocation));

    GL_CHECK(gl::VertexAttribPointer(kUvLocation, 2, GL_FLOAT, GL_FALSE,
                                     static_cast<GLsizei>(sizeof(Vertex)),
                                     reinterpret_cast<void*>(offsetof(Vertex, uv))));
    GL_CHECK(gl::EnableVertexAttribArray(kUvLocation));

    // Unbind VAO to avoid accidental modifications
    GL_CHECK(gl::BindVertexArray(0));
}

Mesh::~Mesh() {
    release();
}

Mesh::Mesh(Mesh&& other) noexcept
    : vao_{std::exchange(other.vao_, 0)}, vbo_{std::exchange(other.vbo_, 0)},
      ebo_{std::exchange(other.ebo_, 0)}, indexCount_{std::exchange(other.indexCount_, 0)},
      blendedIndexCount_{std::exchange(other.blendedIndexCount_, 0)} {}

Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if (this != &other) {
        release();

        vao_ = std::exchange(other.vao_, 0);
        vbo_ = std::exchange(other.vbo_, 0);
        ebo_ = std::exchange(other.ebo_, 0);
        indexCount_ = std::exchange(other.indexCount_, 0);
        blendedIndexCount_ = std::exchange(other.blendedIndexCount_, 0);
    }
    return *this;
}

GLsizei Mesh::indexCount() const noexcept {
    return indexCount_;
}

GLsizei Mesh::opaqueIndexCount() const noexcept {
    return indexCount_ - blendedIndexCount_;
}

GLsizei Mesh::blendedIndexCount() const noexcept {
    return blendedIndexCount_;
}

GLuint Mesh::vao() const noexcept {
    return vao_;
}

void Mesh::release() noexcept {
    if (ebo_ != 0) {
        GL_CHECK(gl::DeleteBuffers(1, &ebo_));
        ebo_ = 0;
    }
    if (vbo_ != 0) {
        GL_CHECK(gl::DeleteBuffers(1, &vbo_));
        vbo_ = 0;
    }
    if (vao_ != 0) {
        GL_CHECK(gl::DeleteVertexArrays(1, &vao_));
        vao_ = 0;
    }
    indexCount_ = 0;
    blendedIndexCount_ = 0;
}

} // namespace engine
