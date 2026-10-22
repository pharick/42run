#include "engine/mesh/mesh.hpp"

#include "engine/gl/gl.hpp"

namespace engine {

Mesh::Mesh(const MeshData& data) : indexCount_{static_cast<GLsizei>(data.indices.size())} {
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
                            static_cast<GLsizeiptr>(data.indices.size() * sizeof(uint32_t)),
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
    if (ebo_ != 0) {
        GL_CHECK(gl::DeleteBuffers(1, &ebo_));
    }
    if (vbo_ != 0) {
        GL_CHECK(gl::DeleteBuffers(1, &vbo_));
    }
    if (vao_ != 0) {
        GL_CHECK(gl::DeleteVertexArrays(1, &vao_));
    }
}

Mesh::Mesh(Mesh&& other) noexcept
    : vao_{other.vao_}, vbo_{other.vbo_}, ebo_{other.ebo_}, indexCount_{other.indexCount_} {
    other.vao_ = 0;
    other.vbo_ = 0;
    other.ebo_ = 0;
    other.indexCount_ = 0;
}

Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if (this != &other) {
        // Clean up existing resources
        if (ebo_ != 0) {
            GL_CHECK(gl::DeleteBuffers(1, &ebo_));
        }
        if (vbo_ != 0) {
            GL_CHECK(gl::DeleteBuffers(1, &vbo_));
        }
        if (vao_ != 0) {
            GL_CHECK(gl::DeleteVertexArrays(1, &vao_));
        }

        // Move resources from other
        vao_ = other.vao_;
        vbo_ = other.vbo_;
        ebo_ = other.ebo_;
        indexCount_ = other.indexCount_;

        // Reset other
        other.vao_ = 0;
        other.vbo_ = 0;
        other.ebo_ = 0;
        other.indexCount_ = 0;
    }
    return *this;
}

void Mesh::draw() const {
    GL_CHECK(gl::BindVertexArray(vao_));
    GL_CHECK(gl::DrawElements(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr));
    GL_CHECK(gl::BindVertexArray(0));
}

GLsizei Mesh::indexCount() const noexcept {
    return indexCount_;
}

GLuint Mesh::vao() const noexcept {
    return vao_;
}

} // namespace engine
