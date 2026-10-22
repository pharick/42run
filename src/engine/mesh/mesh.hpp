#pragma once

#include "engine/mesh/obj.hpp"

#include <GL/glcorearb.h>

namespace engine {

class Mesh {
public:
    static constexpr GLuint kPositionLocation{0};
    static constexpr GLuint kNormalLocation{1};
    static constexpr GLuint kUvLocation{2};

    explicit Mesh(const MeshData& data);

    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;

    Mesh& operator=(const Mesh&) = delete;
    Mesh& operator=(Mesh&& other) noexcept;

    void draw() const;

    [[nodiscard]] GLsizei indexCount() const noexcept;
    [[nodiscard]] GLuint vao() const noexcept;

private:
    GLuint vao_{};
    GLuint vbo_{};
    GLuint ebo_{};
    GLsizei indexCount_{};
};

} // namespace engine
