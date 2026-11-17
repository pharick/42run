// Reads the interface pass back from the shared fake GL: one record per quad, with the uniforms
// the renderer uploaded for it. The shared fake does not know ui.vert / ui.frag's names (it
// returns -1, so those uploads are skipped); `uicapture::install()` puts five entries of the
// loader on top of it that do, and passes everything else through.
//
// Usage: `uicapture::install();` in place of `fakegl::install();`, draw a frame, then read
// `uicapture::quads`. Every DrawElements of the frame is recorded: use it for frames that submit
// interface quads and nothing else. A test that counts allocations reserves `quads` first, or
// measures around the submits only.
#pragma once

#include "engine/gl/gl.hpp"
#include "support/fake_gl.hpp"
#include "support/uniforms.hpp"

#include <array>
#include <vector>

namespace uicapture {

/** One quad as the shader would get it: the values current at its DrawElements. */
struct Quad {
    std::array<float, 4> rect{};      // origin x, y, then width, height; canvas units
    std::array<float, 4> fill{};      // uFillLeft
    std::array<float, 4> fillRight{}; // uFillRight
    std::array<float, 4> border{};    // uBorder
    std::array<float, 4> cut{};       // uCut: top left, top right, bottom right, bottom left
    std::array<float, 4> cell{};      // uCell
    int source{-1};                   // uSource: 0 a shape, 1 a glyph, 2 a picture
    float weight{-1.0F};              // uWeight, atlas texels
    float borderWidth{-1.0F};         // uBorderWidth
    float radius{-1.0F};              // uRadius

    [[nodiscard]] bool shape() const { return source == 0; }
    [[nodiscard]] bool glyph() const { return source == 1; }
    [[nodiscard]] bool picture() const { return source == 2; }
    [[nodiscard]] float left() const { return rect[0]; }
    [[nodiscard]] float bottom() const { return rect[1]; }
    [[nodiscard]] float right() const { return rect[0] + rect[2]; }
    [[nodiscard]] float top() const { return rect[1] + rect[3]; }
};

// Test fixture, reset by install().
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
inline Quad current;            // what the uniforms hold now
inline std::vector<Quad> quads; // one entry per DrawElements, in draw order
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

inline GLint APIENTRY getUniformLocation(GLuint program, const GLchar* name) {
    // The ten per-quad names; the shared fake answers for every other one.
    const GLint quad = uniforms::uiQuadLocation(name);
    if (quad >= 0) {
        return quad;
    }
    return fakegl::fakeGetUniformLocation(program, name);
}
inline void APIENTRY uniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    const std::array<float, 4> v{value[0], value[1], value[2], value[3]};
    if (location == uniforms::kLocUiRect) {
        current.rect = v;
    } else if (location == uniforms::kLocUiFillLeft) {
        current.fill = v;
    } else if (location == uniforms::kLocUiFillRight) {
        current.fillRight = v;
    } else if (location == uniforms::kLocUiBorder) {
        current.border = v;
    } else if (location == uniforms::kLocUiCell) {
        current.cell = v;
    } else if (location == uniforms::kLocUiCut) {
        current.cut = v;
    } else {
        fakegl::fakeUniform4fv(location, count, value);
    }
}
inline void APIENTRY uniform1i(GLint location, GLint v0) {
    if (location == uniforms::kLocUiSource) {
        current.source = v0;
    } else {
        fakegl::fakeUniform1i(location, v0);
    }
}
inline void APIENTRY uniform1f(GLint location, GLfloat v0) {
    if (location == uniforms::kLocUiWeight) {
        current.weight = v0;
    } else if (location == uniforms::kLocUiBorderWidth) {
        current.borderWidth = v0;
    } else if (location == uniforms::kLocUiRadius) {
        current.radius = v0;
    } else {
        fakegl::fakeUniform1f(location, v0);
    }
}
inline void APIENTRY drawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    quads.push_back(current);
    fakegl::fakeDrawElements(mode, count, type, indices);
}

/** The shared fake GL with the five entries above on top; the recording starts empty. */
inline void install() {
    fakegl::install();
    gl::GetUniformLocation = &getUniformLocation;
    gl::Uniform4fv = &uniform4fv;
    gl::Uniform1i = &uniform1i;
    gl::Uniform1f = &uniform1f;
    gl::DrawElements = &drawElements;
    current = Quad{};
    quads.clear();
}

} // namespace uicapture
