#pragma once

#include "engine/data/mesh_data.hpp"

#include <GL/glcorearb.h>

namespace engine {

/**
 * A MeshData uploaded to the GPU: one VAO over an interleaved VBO (the Vertex layout) and a uint32
 * EBO. Owns the GL objects; moves transfer them. Needs a current GL context.
 */
class Mesh {
public:
    /** Vertex attribute locations; objects.vert declares the same three. */
    static constexpr GLuint kPositionLocation{0};
    static constexpr GLuint kNormalLocation{1};
    static constexpr GLuint kUvLocation{2};

    /** Uploads `data`; the MeshData is not needed afterwards. */
    explicit Mesh(const MeshData& data);

    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;

    Mesh& operator=(const Mesh&) = delete;
    Mesh& operator=(Mesh&& other) noexcept;

    [[nodiscard]] GLsizei indexCount() const noexcept;
    /** Indices of the opaque part, from the start of the index buffer. */
    [[nodiscard]] GLsizei opaqueIndexCount() const noexcept;
    /** Indices of the blended part, which follows the opaque one; 0 for most meshes. */
    [[nodiscard]] GLsizei blendedIndexCount() const noexcept;
    [[nodiscard]] GLuint vao() const noexcept;

private:
    /** Deletes the GL objects and zeroes the handles; a no-op on a moved-from mesh. */
    void release() noexcept;

    GLuint vao_{};
    GLuint vbo_{};
    GLuint ebo_{};
    GLsizei indexCount_{};
    GLsizei blendedIndexCount_{};
};

} // namespace engine
