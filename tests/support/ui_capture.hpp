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

#include <array>
#include <cstring>
#include <utility>
#include <vector>

namespace uicapture {

// Locations for the uniforms that tell one quad from another, far from the shared fake's own.
inline constexpr GLint kLocRect = 100;
inline constexpr GLint kLocFillLeft = 101;
inline constexpr GLint kLocFillRight = 102;
inline constexpr GLint kLocBorder = 103;
inline constexpr GLint kLocCell = 104;
inline constexpr GLint kLocSource = 105;
inline constexpr GLint kLocWeight = 106;
inline constexpr GLint kLocBorderWidth = 107;
inline constexpr GLint kLocCut = 108;
inline constexpr GLint kLocRadius = 109;

/** One quad as the shader would get it: the values current at its DrawElements. */
struct Quad {
    std::array<float, 4> rect{};      // origin x, y, then width, height; canvas units
    std::array<float, 4> fill{};      // uFillLeft
    std::array<float, 4> fillRight{}; // uFillRight
    std::array<float, 4> border{};    // uBorder
    std::array<float, 4> cut{};       // uCut: top left, top right, bottom right, bottom left
    std::array<float, 4> cell{};      // uCell
    int source{-1};                   // uSource: 0 a shape, 1 a glyph
    float weight{-1.0F};              // uWeight, atlas texels
    float borderWidth{-1.0F};         // uBorderWidth
    float radius{-1.0F};              // uRadius

    [[nodiscard]] bool glyph() const { return source == 1; }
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
    constexpr std::array<std::pair<const char*, GLint>, 10> kNames{{
        {"uRect", kLocRect},
        {"uFillLeft", kLocFillLeft},
        {"uFillRight", kLocFillRight},
        {"uBorder", kLocBorder},
        {"uCell", kLocCell},
        {"uSource", kLocSource},
        {"uWeight", kLocWeight},
        {"uBorderWidth", kLocBorderWidth},
        {"uCut", kLocCut},
        {"uRadius", kLocRadius},
    }};
    for (const auto& [uniform, location] : kNames) {
        if (std::strcmp(uniform, name) == 0) {
            return location;
        }
    }
    return fakegl::fakeGetUniformLocation(program, name);
}
inline void APIENTRY uniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    const std::array<float, 4> v{value[0], value[1], value[2], value[3]};
    if (location == kLocRect) {
        current.rect = v;
    } else if (location == kLocFillLeft) {
        current.fill = v;
    } else if (location == kLocFillRight) {
        current.fillRight = v;
    } else if (location == kLocBorder) {
        current.border = v;
    } else if (location == kLocCell) {
        current.cell = v;
    } else if (location == kLocCut) {
        current.cut = v;
    } else {
        fakegl::fakeUniform4fv(location, count, value);
    }
}
inline void APIENTRY uniform1i(GLint location, GLint v0) {
    if (location == kLocSource) {
        current.source = v0;
    } else {
        fakegl::fakeUniform1i(location, v0);
    }
}
inline void APIENTRY uniform1f(GLint location, GLfloat v0) {
    if (location == kLocWeight) {
        current.weight = v0;
    } else if (location == kLocBorderWidth) {
        current.borderWidth = v0;
    } else if (location == kLocRadius) {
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
