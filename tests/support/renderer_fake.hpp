// The fake GL table of the three renderer tests, test_renderer.cpp, test_renderer_ui.cpp and
// test_renderer_passes.cpp, and the scene they draw. Every compile and link succeeds, the uniform
// names of the four programs resolve, and what a frame does is recorded call by call: the three
// lists' DrawElements with the state each was drawn in, the two full-screen DrawArrays (the sky
// into the target, the post pass onto the window) apart from them, every uniform upload by
// location, and one ordered `trace` for sequencing checks. It is not support/fake_gl.hpp: that
// one keeps totals for the tests above the engine, this one keeps the exact traffic.
//
// Usage: `installFakeGl();` at the top of a TEST_CASE (resets `g`), `Scene s = makeScene();`,
// draw a frame through `s.renderer`, then read `g`. Name what the file uses once at its top,
// `using rendererfake::g;`, and call it bare. A helper that only one of the three files needs
// stays in that file. The fake asserts on what it is handed (one matrix, one vec4 for an
// interface setting), so those REQUIREs count in the test that drew the frame.
#pragma once

#include "engine/data/mesh_data.hpp"
#include "engine/gl/gl.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/renderer.hpp"
#include "support/assets.hpp"
#include "support/uniforms.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace rendererfake {

// The uniform locations are support/uniforms.hpp's, named here so the tests and the fake below
// spell them bare.
using uniforms::kLocBrightnessZoneCount;
using uniforms::kLocBrightnessZones;
using uniforms::kLocCameraPosition;
using uniforms::kLocContrast;
using uniforms::kLocDepth;
using uniforms::kLocEmissiveLightMask;
using uniforms::kLocFar;
using uniforms::kLocFogColor;
using uniforms::kLocFogEnd;
using uniforms::kLocFogStart;
using uniforms::kLocInverseViewProjection;
using uniforms::kLocLightDirection;
using uniforms::kLocModel;
using uniforms::kLocNear;
using uniforms::kLocNormal;
using uniforms::kLocOutlineEnd;
using uniforms::kLocOutlineStart;
using uniforms::kLocOutlineStrength;
using uniforms::kLocPalette;
using uniforms::kLocPointLightColors;
using uniforms::kLocPointLightCount;
using uniforms::kLocPointLightPositions;
using uniforms::kLocSaturation;
using uniforms::kLocScene;
using uniforms::kLocSkyGround;
using uniforms::kLocSkyHorizon;
using uniforms::kLocSkyline;
using uniforms::kLocSkylineLights;
using uniforms::kLocSkyZenith;
using uniforms::kLocTint;
using uniforms::kLocUiBorder;
using uniforms::kLocUiBorderWidth;
using uniforms::kLocUiCell;
using uniforms::kLocUiCut;
using uniforms::kLocUiFillLeft;
using uniforms::kLocUiFillRight;
using uniforms::kLocUiFontMap;
using uniforms::kLocUiPictureMap;
using uniforms::kLocUiPixel;
using uniforms::kLocUiProjection;
using uniforms::kLocUiRadius;
using uniforms::kLocUiRect;
using uniforms::kLocUiSource;
using uniforms::kLocUiSpread;
using uniforms::kLocUiWeight;
using uniforms::kLocViewProjection;
using uniforms::kLocVignette;

/** True for the sky's skyline sampler and its lights (M4.11b), recorded apart like its colors. */
constexpr bool isSkylineSetting(GLint location) {
    return location == kLocSkyline || location == kLocSkylineLights;
}
/** True for the three sky colors: recorded apart, so `vec3s` stays the objects program's. */
constexpr bool isSkyColor(GLint location) {
    return location >= kLocSkyZenith && location <= kLocSkyGround;
}
/**
 * True for the post pass's settings (M4.6, M4.6c), recorded apart for the same reason. The two
 * samplers are ints and stay in `ints`.
 */
constexpr bool isPostSetting(GLint location) {
    return (location >= kLocVignette && location <= kLocTint) ||
           (location >= kLocNear && location <= kLocOutlineStrength);
}
/**
 * True for the interface pass's floats, vec4s and ints (M4.17a, M4.17b, M4.18a), recorded apart
 * too. Its projection is a matrix and stays in `mat4s`.
 */
constexpr bool isUiSetting(GLint location) {
    return location >= kLocUiRect && location <= kLocUiPictureMap;
}

/** One upload of an interface setting: a float or an int, or a vec4's four. */
struct UiUpload {
    GLint location;
    std::array<float, 4> value; // a float or an int setting fills the first
    GLuint program;             // current when it was uploaded
    std::size_t draws;          // DrawElements calls recorded before it: which draw it is for
};

/** One upload of a post setting: a float, or the tint's three. */
struct PostUpload {
    GLint location;
    std::array<float, 3> value; // a float setting fills the first
    GLuint program;             // current when it was uploaded
};

/** One DrawElements call, an item of the three lists, with the state it was drawn in. */
struct DrawCall {
    GLuint vao;
    GLsizei count;
    GLenum mode;
    GLenum type;
    std::size_t offset; // bytes into the index buffer: the `indices` argument
    bool blend;         // GL_BLEND enabled when it was drawn
    bool depthMask;     // depth writes on when it was drawn
    bool depthTest;     // GL_DEPTH_TEST enabled when it was drawn
    bool cullFace;      // GL_CULL_FACE enabled when it was drawn
    GLuint framebuffer; // bound when it was drawn; 0 is the window
    GLuint program;     // current when it was drawn
};

/**
 * One DrawArrays call: a full-screen triangle, the sky's into the target or the post pass's
 * onto the window.
 */
struct SkyDraw {
    GLuint vao;
    GLuint program;
    GLint first;
    GLsizei count;
    GLenum mode;
    bool depthTest;     // GL_DEPTH_TEST enabled when it was drawn
    bool blend;         // GL_BLEND enabled when it was drawn
    GLuint framebuffer; // bound when it was drawn; 0 is the window
};

/** The fake driver's state and everything it recorded, each list in call order. */
struct FakeGl {
    GLuint nextId{1};
    // Shader path.
    GLuint currentProgram{0};
    std::set<GLuint> livePrograms;
    // Texture path.
    std::set<GLuint> liveTextures;
    // Framebuffer path (M4.6): the scene's off-screen target.
    std::set<GLuint> liveFramebuffers;
    GLuint boundFramebuffer{0}; // 0 is the window
    GLenum activeUnit{GL_TEXTURE0};
    GLuint boundTexture{0};
    std::vector<std::pair<GLenum, GLuint>> textureBinds; // (active unit, texture)
    std::map<GLuint, std::vector<GLenum>> drawBuffers;   // framebuffer -> its DrawBuffers list
    std::map<GLuint, GLint> textureFormats;              // internal format of each TexImage2D
    std::map<GLuint, GLint> minFilters;                  // GL_TEXTURE_MIN_FILTER of each texture
    std::map<GLuint, GLint> magFilters;                  // GL_TEXTURE_MAG_FILTER of each texture
    // Mesh path.
    GLuint boundVao{0};
    std::vector<GLuint> vaoBinds;          // every BindVertexArray argument, 0 included
    std::vector<GLuint> vaoBindPrograms;   // the program current at each of them
    GLuint uiProgram{0};                   // current when uProjectionMatrix went up; 0 before
    std::vector<DrawCall> draws;           // DrawElements: the three submit lists
    std::vector<SkyDraw> skyDraws;         // DrawArrays into a framebuffer: the sky
    std::vector<SkyDraw> postDraws;        // DrawArrays onto the window: the post pass (M4.6)
    std::vector<GLuint> clearFramebuffers; // the framebuffer bound at each Clear
    // Frame setup.
    std::vector<std::array<GLint, 4>> viewports;
    std::vector<std::array<float, 4>> clearColors;
    std::vector<GLbitfield> clears;
    int clearsWithDepthMaskOff{0}; // a Clear that could not clear the depth buffer
    std::set<GLenum> enabled;
    bool depthMask{true};       // what the last DepthMask set
    GLenum blendSource{GL_ONE}; // the last BlendFunc, GL's defaults before
    GLenum blendDestination{GL_ZERO};
    // Uniform uploads, in call order.
    std::vector<std::pair<GLint, std::array<float, 16>>> mat4s;
    std::vector<std::pair<GLint, std::array<float, 3>>> vec3s;     // the objects program's
    std::vector<std::pair<GLint, std::array<float, 3>>> skyColors; // the sky program's three
    std::vector<std::pair<GLint, float>> skylineUploads; // its skyline: the unit, the lights
    std::vector<std::pair<GLint, int>> ints;
    std::vector<std::pair<GLint, float>> floats;
    std::vector<PostUpload> postUploads; // the post pass's settings, in call order
    std::vector<UiUpload> uiUploads;     // the interface pass's settings, in call order
    std::vector<std::pair<GLint, std::vector<std::array<float, 3>>>> vec3Arrays;
    std::vector<std::pair<GLint, std::vector<std::array<float, 4>>>> vec4Arrays;
    // Everything above that endFrame touches, as one ordered trace for sequencing checks.
    std::vector<std::string> trace;
};

// Test fixture, reset by installFakeGl(). Two suppressions, one per line, so clang-format
// cannot wrap a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
inline FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// --- shader stand-ins: every compile and link succeeds, the names above resolve.
inline GLuint APIENTRY fakeCreateShader(GLenum /*type*/) {
    return g.nextId++;
}
inline void APIENTRY fakeShaderSource(GLuint /*shader*/, GLsizei /*count*/,
                                      const GLchar* const* /*s*/, const GLint* /*length*/) {}
inline void APIENTRY fakeCompileShader(GLuint /*shader*/) {}
inline void APIENTRY fakeGetShaderiv(GLuint /*shader*/, GLenum pname, GLint* params) {
    *params = pname == GL_COMPILE_STATUS ? GL_TRUE : 0;
}
inline void APIENTRY fakeGetShaderInfoLog(GLuint /*shader*/, GLsizei bufSize, GLsizei* length,
                                          GLchar* infoLog) {
    if (bufSize > 0) {
        infoLog[0] = '\0';
    }
    if (length != nullptr) {
        *length = 0;
    }
}
inline void APIENTRY fakeDeleteShader(GLuint /*shader*/) {}
inline GLuint APIENTRY fakeCreateProgram() {
    const GLuint id = g.nextId++;
    g.livePrograms.insert(id);
    return id;
}
inline void APIENTRY fakeAttachShader(GLuint /*program*/, GLuint /*shader*/) {}
inline void APIENTRY fakeDetachShader(GLuint /*program*/, GLuint /*shader*/) {}
inline void APIENTRY fakeLinkProgram(GLuint /*program*/) {}
inline void APIENTRY fakeGetProgramiv(GLuint /*program*/, GLenum pname, GLint* params) {
    *params = pname == GL_LINK_STATUS ? GL_TRUE : 0;
}
inline void APIENTRY fakeGetProgramInfoLog(GLuint /*program*/, GLsizei bufSize, GLsizei* length,
                                           GLchar* infoLog) {
    fakeGetShaderInfoLog(0, bufSize, length, infoLog);
}
inline void APIENTRY fakeUseProgram(GLuint program) {
    g.currentProgram = program;
    g.trace.emplace_back("UseProgram");
}
inline void APIENTRY fakeDeleteProgram(GLuint program) {
    g.livePrograms.erase(program);
}
inline GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* name) {
    return uniforms::location(name);
}
inline void APIENTRY fakeUniform1i(GLint location, GLint v0) {
    if (isUiSetting(location)) { // the atlas' sampler and a quad's source: `ints` stays the others'
        g.uiUploads.push_back({.location = location,
                               .value = {static_cast<float>(v0), 0.0F, 0.0F, 0.0F},
                               .program = g.currentProgram,
                               .draws = g.draws.size()});
    } else if (isSkylineSetting(location)) {
        g.skylineUploads.emplace_back(location, static_cast<float>(v0));
    } else {
        g.ints.emplace_back(location, v0);
    }
    g.trace.emplace_back("Uniform1i " + std::to_string(location));
}
inline void APIENTRY fakeUniform1f(GLint location, GLfloat v0) {
    if (isPostSetting(location)) {
        g.postUploads.push_back(
            {.location = location, .value = {v0, 0.0F, 0.0F}, .program = g.currentProgram});
    } else if (isUiSetting(location)) {
        g.uiUploads.push_back({.location = location,
                               .value = {v0, 0.0F, 0.0F, 0.0F},
                               .program = g.currentProgram,
                               .draws = g.draws.size()});
    } else if (isSkylineSetting(location)) {
        g.skylineUploads.emplace_back(location, v0);
    } else {
        g.floats.emplace_back(location, v0);
    }
    g.trace.emplace_back("Uniform1f " + std::to_string(location));
}
inline void APIENTRY fakeUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
    if (isPostSetting(location)) {
        g.postUploads.push_back(
            {.location = location, .value = {v0, v1, v2}, .program = g.currentProgram});
    } else {
        (isSkyColor(location) ? g.skyColors : g.vec3s)
            .emplace_back(location, std::array<float, 3>{v0, v1, v2});
    }
    g.trace.emplace_back("Uniform3f " + std::to_string(location));
}
inline void APIENTRY fakeUniform3fv(GLint location, GLsizei count, const GLfloat* value) {
    const auto n = static_cast<std::size_t>(count);
    std::vector<std::array<float, 3>> values;
    values.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        values.push_back({value[3 * i], value[(3 * i) + 1], value[(3 * i) + 2]});
    }
    g.vec3Arrays.emplace_back(location, std::move(values));
    g.trace.emplace_back("Uniform3fv " + std::to_string(location));
}
inline void APIENTRY fakeUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    g.trace.emplace_back("Uniform4fv " + std::to_string(location));
    if (isUiSetting(
            location)) { // ShaderProgram::setVec4: one vec4, so `vec4Arrays` stays the lights'
        REQUIRE(count == 1);
        g.uiUploads.push_back({.location = location,
                               .value = {value[0], value[1], value[2], value[3]},
                               .program = g.currentProgram,
                               .draws = g.draws.size()});
        return;
    }
    const auto n = static_cast<std::size_t>(count);
    std::vector<std::array<float, 4>> values;
    values.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        values.push_back(
            {value[4 * i], value[(4 * i) + 1], value[(4 * i) + 2], value[(4 * i) + 3]});
    }
    g.vec4Arrays.emplace_back(location, std::move(values));
}
inline void APIENTRY fakeUniformMatrix4fv(GLint location, GLsizei count, GLboolean /*transpose*/,
                                          const GLfloat* value) {
    REQUIRE(count == 1);
    std::array<float, 16> m{};
    std::copy_n(value, m.size(), m.begin());
    g.mat4s.emplace_back(location, m);
    if (location == kLocUiProjection) {
        g.uiProgram = g.currentProgram; // only ui.vert declares that name
    }
    g.trace.emplace_back("UniformMatrix4fv " + std::to_string(location));
}

// --- texture stand-ins.
inline void APIENTRY fakeGenTextures(GLsizei n, GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        textures[i] = g.nextId++;
        g.liveTextures.insert(textures[i]);
    }
}
inline void APIENTRY fakeDeleteTextures(GLsizei n, const GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveTextures.erase(textures[i]);
    }
}
inline void APIENTRY fakeGenFramebuffers(GLsizei n, GLuint* framebuffers) {
    for (GLsizei i = 0; i < n; ++i) {
        framebuffers[i] = g.nextId++;
        g.liveFramebuffers.insert(framebuffers[i]);
    }
}
inline void APIENTRY fakeDeleteFramebuffers(GLsizei n, const GLuint* framebuffers) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveFramebuffers.erase(framebuffers[i]);
    }
}
inline void APIENTRY fakeBindFramebuffer(GLenum /*target*/, GLuint framebuffer) {
    g.boundFramebuffer = framebuffer;
    g.trace.emplace_back("BindFramebuffer " + std::to_string(framebuffer));
}
inline void APIENTRY fakeFramebufferTexture2D(GLenum /*target*/, GLenum /*attachment*/,
                                              GLenum /*textarget*/, GLuint /*texture*/,
                                              GLint /*level*/) {}
inline void APIENTRY fakeDrawBuffers(GLsizei n, const GLenum* buffers) {
    // Kept by the framebuffer bound at the call, as GL keeps it.
    g.drawBuffers[g.boundFramebuffer] = std::vector<GLenum>(buffers, buffers + n);
    g.trace.emplace_back("DrawBuffers " + std::to_string(g.boundFramebuffer));
}
inline GLenum APIENTRY fakeCheckFramebufferStatus(GLenum /*target*/) {
    return GL_FRAMEBUFFER_COMPLETE;
}
inline void APIENTRY fakeActiveTexture(GLenum unit) {
    g.activeUnit = unit;
}
inline void APIENTRY fakeBindTexture(GLenum /*target*/, GLuint texture) {
    g.boundTexture = texture;
    g.textureBinds.emplace_back(g.activeUnit, texture);
    g.trace.emplace_back("BindTexture");
}
inline void APIENTRY fakePixelStorei(GLenum /*pname*/, GLint /*param*/) {}
inline void APIENTRY fakeTexImage2D(GLenum /*target*/, GLint /*level*/, GLint internalFormat,
                                    GLsizei /*width*/, GLsizei /*height*/, GLint /*border*/,
                                    GLenum /*format*/, GLenum /*type*/, const void* /*pixels*/) {
    if (!g.textureBinds.empty()) { // the texture bound last is the one being filled
        g.textureFormats[g.textureBinds.back().second] = internalFormat;
    }
}
inline void APIENTRY fakeTexParameteri(GLenum /*target*/, GLenum pname, GLint param) {
    if (pname == GL_TEXTURE_MIN_FILTER) {
        g.minFilters[g.boundTexture] = param;
    } else if (pname == GL_TEXTURE_MAG_FILTER) {
        g.magFilters[g.boundTexture] = param;
    }
}

// --- mesh stand-ins.
inline void APIENTRY fakeGenVertexArrays(GLsizei n, GLuint* arrays) {
    for (GLsizei i = 0; i < n; ++i) {
        arrays[i] = g.nextId++;
    }
}
inline void APIENTRY fakeBindVertexArray(GLuint array) {
    g.boundVao = array;
    g.vaoBinds.push_back(array);
    g.vaoBindPrograms.push_back(g.currentProgram);
    g.trace.emplace_back("BindVertexArray " + std::to_string(array));
}
inline void APIENTRY fakeGenBuffers(GLsizei n, GLuint* buffers) {
    for (GLsizei i = 0; i < n; ++i) {
        buffers[i] = g.nextId++;
    }
}
inline void APIENTRY fakeBindBuffer(GLenum /*target*/, GLuint /*buffer*/) {}
inline void APIENTRY fakeBufferData(GLenum /*target*/, GLsizeiptr /*size*/, const void* /*data*/,
                                    GLenum /*usage*/) {}
inline void APIENTRY fakeVertexAttribPointer(GLuint /*index*/, GLint /*size*/, GLenum /*type*/,
                                             GLboolean /*normalized*/, GLsizei /*stride*/,
                                             const void* /*pointer*/) {}
inline void APIENTRY fakeEnableVertexAttribArray(GLuint /*index*/) {}
inline void APIENTRY fakeDrawElements(GLenum mode, GLsizei count, GLenum type,
                                      const void* indices) {
    g.draws.push_back({.vao = g.boundVao,
                       .count = count,
                       .mode = mode,
                       .type = type,
                       .offset = reinterpret_cast<std::uintptr_t>(indices),
                       .blend = g.enabled.contains(GL_BLEND),
                       .depthMask = g.depthMask,
                       .depthTest = g.enabled.contains(GL_DEPTH_TEST),
                       .cullFace = g.enabled.contains(GL_CULL_FACE),
                       .framebuffer = g.boundFramebuffer,
                       .program = g.currentProgram});
    g.trace.emplace_back("DrawElements " + std::to_string(g.boundVao));
}
inline void APIENTRY fakeDrawArrays(GLenum mode, GLint first, GLsizei count) {
    (g.boundFramebuffer == 0 ? g.postDraws : g.skyDraws)
        .push_back({.vao = g.boundVao,
                    .program = g.currentProgram,
                    .first = first,
                    .count = count,
                    .mode = mode,
                    .depthTest = g.enabled.contains(GL_DEPTH_TEST),
                    .blend = g.enabled.contains(GL_BLEND),
                    .framebuffer = g.boundFramebuffer});
    g.trace.emplace_back("DrawArrays " + std::to_string(g.boundVao));
}
inline void APIENTRY fakeDeleteBuffers(GLsizei /*n*/, const GLuint* /*buffers*/) {}
inline void APIENTRY fakeDeleteVertexArrays(GLsizei /*n*/, const GLuint* /*arrays*/) {}

// --- frame setup stand-ins.
inline void APIENTRY fakeViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    g.viewports.push_back({x, y, width, height});
    g.trace.emplace_back("Viewport");
}
inline void APIENTRY fakeClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) {
    g.clearColors.push_back({r, gg, b, a});
    g.trace.emplace_back("ClearColor");
}
inline void APIENTRY fakeClear(GLbitfield mask) {
    g.clears.push_back(mask);
    g.clearFramebuffers.push_back(g.boundFramebuffer);
    g.clearsWithDepthMaskOff += g.depthMask ? 0 : 1;
    g.trace.emplace_back("Clear");
}
inline void APIENTRY fakeEnable(GLenum cap) {
    g.enabled.insert(cap);
    g.trace.emplace_back("Enable " + std::to_string(cap));
}
inline void APIENTRY fakeDisable(GLenum cap) {
    g.enabled.erase(cap);
    g.trace.emplace_back("Disable " + std::to_string(cap));
}
inline void APIENTRY fakeBlendFunc(GLenum sfactor, GLenum dfactor) {
    g.blendSource = sfactor;
    g.blendDestination = dfactor;
}
inline void APIENTRY fakeDepthMask(GLboolean flag) {
    g.depthMask = flag != GL_FALSE;
}
inline void APIENTRY fakePolygonMode(GLenum /*face*/, GLenum mode) {
    g.trace.emplace_back(mode == GL_LINE ? "PolygonMode LINE" : "PolygonMode FILL");
}
inline GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR; // GL_CHECK drains this in Debug builds
}

/** Fresh state, and every entry of the loader table the renderer calls pointed at a stand-in. */
inline void installFakeGl() {
    g = FakeGl{};
    gl::CreateShader = &fakeCreateShader;
    gl::ShaderSource = &fakeShaderSource;
    gl::CompileShader = &fakeCompileShader;
    gl::GetShaderiv = &fakeGetShaderiv;
    gl::GetShaderInfoLog = &fakeGetShaderInfoLog;
    gl::DeleteShader = &fakeDeleteShader;
    gl::CreateProgram = &fakeCreateProgram;
    gl::AttachShader = &fakeAttachShader;
    gl::DetachShader = &fakeDetachShader;
    gl::LinkProgram = &fakeLinkProgram;
    gl::GetProgramiv = &fakeGetProgramiv;
    gl::GetProgramInfoLog = &fakeGetProgramInfoLog;
    gl::UseProgram = &fakeUseProgram;
    gl::DeleteProgram = &fakeDeleteProgram;
    gl::GetUniformLocation = &fakeGetUniformLocation;
    gl::Uniform1i = &fakeUniform1i;
    gl::Uniform1f = &fakeUniform1f;
    gl::Uniform3f = &fakeUniform3f;
    gl::Uniform3fv = &fakeUniform3fv;
    gl::Uniform4fv = &fakeUniform4fv;
    gl::UniformMatrix4fv = &fakeUniformMatrix4fv;
    gl::GenTextures = &fakeGenTextures;
    gl::DeleteTextures = &fakeDeleteTextures;
    gl::GenFramebuffers = &fakeGenFramebuffers;
    gl::DeleteFramebuffers = &fakeDeleteFramebuffers;
    gl::BindFramebuffer = &fakeBindFramebuffer;
    gl::FramebufferTexture2D = &fakeFramebufferTexture2D;
    gl::DrawBuffers = &fakeDrawBuffers;
    gl::CheckFramebufferStatus = &fakeCheckFramebufferStatus;
    gl::ActiveTexture = &fakeActiveTexture;
    gl::BindTexture = &fakeBindTexture;
    gl::PixelStorei = &fakePixelStorei;
    gl::TexImage2D = &fakeTexImage2D;
    gl::TexParameteri = &fakeTexParameteri;
    gl::GenVertexArrays = &fakeGenVertexArrays;
    gl::BindVertexArray = &fakeBindVertexArray;
    gl::GenBuffers = &fakeGenBuffers;
    gl::BindBuffer = &fakeBindBuffer;
    gl::BufferData = &fakeBufferData;
    gl::VertexAttribPointer = &fakeVertexAttribPointer;
    gl::EnableVertexAttribArray = &fakeEnableVertexAttribArray;
    gl::DrawElements = &fakeDrawElements;
    gl::DrawArrays = &fakeDrawArrays;
    gl::DeleteBuffers = &fakeDeleteBuffers;
    gl::DeleteVertexArrays = &fakeDeleteVertexArrays;
    gl::Viewport = &fakeViewport;
    gl::ClearColor = &fakeClearColor;
    gl::Clear = &fakeClear;
    gl::Enable = &fakeEnable;
    gl::Disable = &fakeDisable;
    gl::BlendFunc = &fakeBlendFunc;
    gl::DepthMask = &fakeDepthMask;
    gl::PolygonMode = &fakePolygonMode;
    gl::GetError = &fakeGetError;
}

// --- what the tests draw and how they read it back.

inline constexpr float kTol = 1e-4F; // approxEq's default

constexpr math::Vec3 v3(float x, float y, float z) noexcept {
    return math::Vec3(x, y, z);
}

/** True when every element of `a` is within `tol` of the uploaded matrix `b`. */
inline bool approxEq(const math::Mat4& a, const std::array<float, 16>& b, float tol = kTol) {
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (std::fabs(a.m[i] - b[i]) > tol) {
            return false;
        }
    }
    return true;
}

/** An uploaded matrix as a Mat4. */
inline math::Mat4 asMat4(const std::array<float, 16>& m) {
    math::Mat4 out;
    out.m = m;
    return out;
}

/** A one-triangle mesh; `indexCount` tells meshes apart in the recorded draws. */
inline engine::MeshData triangle(std::uint32_t copies) {
    engine::MeshData data;
    data.vertices = {
        {.position = v3(0, 0, 0), .normal = v3(0, 1, 0), .uv = math::Vec2(0, 0)},
        {.position = v3(1, 0, 0), .normal = v3(0, 1, 0), .uv = math::Vec2(1, 0)},
        {.position = v3(0, 0, -1), .normal = v3(0, 1, 0), .uv = math::Vec2(0, 1)},
    };
    for (std::uint32_t c = 0; c < copies; ++c) {
        data.indices.insert(data.indices.end(), {0, 1, 2});
    }
    return data;
}

/** Every matrix uploaded to `location`, in call order. */
inline std::vector<math::Mat4> uploadsAt(GLint location) {
    std::vector<math::Mat4> out;
    for (const auto& [loc, m] : g.mat4s) {
        if (loc == location) {
            out.push_back(asMat4(m));
        }
    }
    return out;
}

/**
 * The VAO binds of the two mesh lists: every BindVertexArray of the frame but those of the
 * renderer's own meshes. Its triangle: the sky's pair (the triangle, then 0), which opens
 * endFrame, and the post pass's bind of it between the lit list and the overlays. Its unit quad
 * (M4.17a): the interface pass's pair (the quad, then 0), made with the interface program
 * current, after the wireframes.
 */
inline std::vector<GLuint> listVaoBinds() {
    std::vector<GLuint> out;
    for (std::size_t i = 0; i < g.vaoBinds.size(); ++i) {
        if (g.uiProgram == 0 || g.vaoBindPrograms[i] != g.uiProgram) {
            out.push_back(g.vaoBinds[i]);
        }
    }
    if (g.skyDraws.empty()) {
        return out;
    }
    const GLuint triangle = g.skyDraws.front().vao;
    if (out.size() >= 2 && out[0] == triangle && out[1] == 0) {
        out.erase(out.begin(), out.begin() + 2);
    }
    std::erase(out, triangle);
    return out;
}

/** A renderer over the shipped assets, two meshes to submit and a camera to draw them with. */
struct Scene {
    engine::Renderer renderer;
    engine::Mesh a; // one triangle
    engine::Mesh b; // two triangles
    engine::Camera camera;
};

/**
 * Empties what a frame records: the trace, the binds, the draws and the uploads but `floats`.
 * The frame setup (viewports, clears, enabled caps) and the live ids stay. Mesh construction
 * binds and unbinds VAOs: this starts a frame's recording clean.
 */
inline void clearRecording() {
    g.trace.clear();
    g.vaoBinds.clear();
    g.vaoBindPrograms.clear();
    g.uiUploads.clear();
    g.draws.clear();
    g.skyDraws.clear();
    g.postDraws.clear();
    g.postUploads.clear();
    g.clearFramebuffers.clear();
    g.mat4s.clear();
    g.vec3s.clear();
    g.skyColors.clear();
    g.skylineUploads.clear();
    g.ints.clear();
    g.vec3Arrays.clear();
    g.vec4Arrays.clear();
    g.textureBinds.clear();
}

/**
 * A scene whose two meshes are uploaded and whose recording is cleared after them. Needs
 * installFakeGl() first. Aborts when the renderer does not load.
 */
inline Scene makeScene() {
    Scene s{
        .renderer = assets::makeRenderer(),
        .a = engine::Mesh(triangle(1)),
        .b = engine::Mesh(triangle(2)),
        .camera = engine::Camera{},
    };
    clearRecording();
    return s;
}

} // namespace rendererfake
