// Shared fake GL table for tests that need Mesh, Texture, ShaderProgram or Renderer to run
// without a context: ids are handed out, every compile and link succeeds, the objects and sky
// shaders' uniform names resolve, and the things game-level tests ask about are recorded (draw
// calls, VAO binds, uModelMatrix uploads, the sky, the clear color, live object ids for leak
// checks).
//
// Tests that assert on one subsystem's exact GL traffic (test_shader, test_obj, test_bmp,
// test_renderer) keep their own scripted tables; this one is for everything above the engine.
//
// Usage: `fakegl::install();` at the top of a TEST_CASE (resets `fakegl::g`), then drive the
// code under test and inspect `fakegl::g`. The recording vectors grow per draw; a test that
// counts allocations across frames clears them each frame so their capacity is reused.
#pragma once

#include "engine/gl/gl.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

namespace fakegl {

// Uniform locations the fake driver hands out for the names objects.vert / objects.frag and
// sky.vert / sky.frag declare. One table for both programs: the names do not collide.
inline constexpr GLint kLocPalette = 0;
inline constexpr GLint kLocViewProjection = 1;
inline constexpr GLint kLocLightDirection = 2;
inline constexpr GLint kLocModel = 3;
inline constexpr GLint kLocNormal = 4;
inline constexpr GLint kLocEmissiveLightMask = 5;
inline constexpr GLint kLocBrightnessZones = 6;
inline constexpr GLint kLocBrightnessZoneCount = 7;
inline constexpr GLint kLocPointLightPositions = 8;
inline constexpr GLint kLocPointLightColors = 9;
inline constexpr GLint kLocPointLightCount = 10;
inline constexpr GLint kLocCameraPosition = 11;
inline constexpr GLint kLocFogColor = 12;
inline constexpr GLint kLocFogStart = 13;
inline constexpr GLint kLocFogEnd = 14;
inline constexpr GLint kLocInverseViewProjection = 15;
inline constexpr GLint kLocSkyZenith = 16;
inline constexpr GLint kLocSkyHorizon = 17;
inline constexpr GLint kLocSkyGround = 18;
// post.frag (M4.6).
inline constexpr GLint kLocScene = 19;
inline constexpr GLint kLocVignette = 20;
inline constexpr GLint kLocSaturation = 21;
inline constexpr GLint kLocContrast = 22;
inline constexpr GLint kLocTint = 23;
// post.frag's outline (M4.6c).
inline constexpr GLint kLocDepth = 24;
inline constexpr GLint kLocNear = 25;
inline constexpr GLint kLocFar = 26;
inline constexpr GLint kLocOutlineStart = 27;
inline constexpr GLint kLocOutlineEnd = 28;
inline constexpr GLint kLocOutlineStrength = 29;

struct State {
    GLuint nextId{1};
    GLuint boundVao{0};
    GLuint currentProgram{0};
    std::set<GLuint> liveVaos;
    std::set<GLuint> liveBuffers;
    std::set<GLuint> liveTextures;
    std::set<GLuint> liveFramebuffers; // M4.6: the scene's off-screen target
    GLuint boundFramebuffer{0};        // 0 is the window
    // The post pass (M4.6): the second DrawArrays of a frame, the only one drawn to the window.
    int postDraws{0};              // DrawArrays calls with the window bound
    int postDrawsWithDepthTest{0}; // of those, drawn with the depth test on
    int postDrawsBeforeScene{0};   // of those, before any DrawElements of the frame
    GLuint postProgram{0};         // the program current at the last of them
    int drawsToWindow{0};          // DrawElements with the window bound: wireframes and HUD
    int drawsToTarget{0};          // DrawElements with a framebuffer bound: the lit list
    int overlayDrawsBeforePost{0}; // DrawElements to the window before the frame's post draw
    int postDrawsThisFrame{0};     // post draws since the last Clear
    int drawsToTargetThisFrame{0}; // DrawElements into a framebuffer since the last Clear
    int clearsOfWindow{0};         // Clear calls with the window bound
    int clearsOfTarget{0};         // Clear calls with a framebuffer bound
    math::Vec3 lastTint;           // the last uTint upload
    // The last uVignette, uSaturation and uContrast uploads; -1 until the first. Plain fields,
    // not a growing list: the allocation tests count what a frame allocates.
    float lastVignette{-1.0F};
    float lastSaturation{-1.0F};
    float lastContrast{-1.0F};
    // The outline's uploads (M4.6c), kept the same way: -1 until the first.
    float lastNear{-1.0F};
    float lastFar{-1.0F};
    float lastOutlineStart{-1.0F};
    float lastOutlineEnd{-1.0F};
    float lastOutline{-1.0F}; // uOutlineStrength
    int lastDepthUnit{-1};    // the unit uDepth was pointed at
    std::set<GLuint> liveShaders;
    std::set<GLuint> livePrograms;
    int drawCalls{0};             // DrawElements calls: the three lists
    int vaoBinds{0};              // non-zero BindVertexArray calls
    std::vector<GLuint> drawVaos; // the VAO bound at each DrawElements
    // The sky pass (M4.11): one DrawArrays per frame, before every DrawElements, depth test off.
    bool depthTest{false};                // GL_DEPTH_TEST as Enable/Disable left it
    int drawsThisFrame{0};                // DrawElements since the last Clear
    int skyDraws{0};                      // DrawArrays calls
    int skyDrawsWithDepthTest{0};         // of those, drawn with the depth test on
    int skyDrawsAfterScene{0};            // of those, after a DrawElements of the frame
    GLuint skyProgram{0};                 // the program current at the last DrawArrays
    math::Mat4 lastInverseViewProjection; // the last uInverseViewProjection upload
    math::Vec3 lastSkyZenith;             // the last uSkyZenith upload
    math::Vec3 lastSkyHorizon;            // the last uSkyHorizon upload
    math::Vec3 lastSkyGround;             // the last uSkyGround upload
    // The glass pass (M4.12): blending on and depth writes off around the blended draws.
    bool blend{false};          // GL_BLEND as Enable/Disable left it
    bool depthMask{true};       // what the last DepthMask set
    GLenum blendSource{GL_ONE}; // the last BlendFunc, GL's defaults before
    GLenum blendDestination{GL_ZERO};
    std::vector<math::Mat4> modelMatrices;            // every uModelMatrix upload, in draw order
    math::Vec3 lastClearColor;                        // what the last ClearColor set
    std::array<math::Vec3, 16> brightnessZones{};     // the last uBrightnessZones upload
    std::size_t brightnessZoneUpload{0};              // entries that upload carried
    std::vector<int> brightnessZoneCounts;            // every uBrightnessZoneCount upload
    std::array<math::Vec4, 64> pointLightPositions{}; // the last uPointLightPositions upload
    std::array<math::Vec3, 64> pointLightColors{};    // the last uPointLightColors upload
    std::size_t pointLightUpload{0};                  // entries the positions upload carried
    std::vector<int> pointLightCounts;                // every uPointLightCount upload
    math::Vec3 lastCameraPosition;                    // the last uCameraPosition upload
    math::Vec3 lastFogColor;                          // the last uFogColor upload
    std::vector<std::pair<GLint, float>> floats;      // every Uniform1f upload, in call order
};

// Test fixture, reset by install(). Two suppressions, one per line, so clang-format cannot wrap
// a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
inline State g;

/** Draws a frame can record without `g`'s vectors growing; allocation-counting tests reserve it. */
inline constexpr std::size_t kRecordingCapacity{8192};
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// --- ids
inline void genIds(GLsizei n, GLuint* ids, std::set<GLuint>& live) {
    for (GLsizei i = 0; i < n; ++i) {
        ids[i] = g.nextId++;
        live.insert(ids[i]);
    }
}
inline void deleteIds(GLsizei n, const GLuint* ids, std::set<GLuint>& live) {
    for (GLsizei i = 0; i < n; ++i) {
        live.erase(ids[i]);
    }
}

// --- shader stand-ins: every compile and link succeeds, nineteen known uniform names.
inline GLuint APIENTRY fakeCreateShader(GLenum /*type*/) {
    const GLuint id = g.nextId++;
    g.liveShaders.insert(id);
    return id;
}
inline void APIENTRY fakeShaderSource(GLuint /*shader*/, GLsizei /*count*/,
                                      const GLchar* const* /*string*/, const GLint* /*length*/) {}
inline void APIENTRY fakeCompileShader(GLuint /*shader*/) {}
inline void APIENTRY fakeStatusOk(GLuint /*id*/, GLenum pname, GLint* params) {
    *params = (pname == GL_COMPILE_STATUS || pname == GL_LINK_STATUS) ? GL_TRUE : 0;
}
inline void APIENTRY fakeEmptyLog(GLuint /*id*/, GLsizei bufSize, GLsizei* length, GLchar* log) {
    if (bufSize > 0) {
        log[0] = '\0';
    }
    if (length != nullptr) {
        *length = 0;
    }
}
inline void APIENTRY fakeDeleteShader(GLuint shader) {
    g.liveShaders.erase(shader);
}
inline GLuint APIENTRY fakeCreateProgram() {
    const GLuint id = g.nextId++;
    g.livePrograms.insert(id);
    return id;
}
inline void APIENTRY fakeAttachShader(GLuint /*program*/, GLuint /*shader*/) {}
inline void APIENTRY fakeDetachShader(GLuint /*program*/, GLuint /*shader*/) {}
inline void APIENTRY fakeLinkProgram(GLuint /*program*/) {}
inline void APIENTRY fakeUseProgram(GLuint program) {
    g.currentProgram = program;
}
inline void APIENTRY fakeDeleteProgram(GLuint program) {
    g.livePrograms.erase(program);
}
inline GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* name) {
    constexpr std::array<std::pair<const char*, GLint>, 30> kUniforms{{
        {"uPalette", kLocPalette},
        {"uEmissiveLightMask", kLocEmissiveLightMask},
        {"uViewProjectionMatrix", kLocViewProjection},
        {"uLightDirection", kLocLightDirection},
        {"uModelMatrix", kLocModel},
        {"uNormalMatrix", kLocNormal},
        {"uBrightnessZones", kLocBrightnessZones},
        {"uBrightnessZoneCount", kLocBrightnessZoneCount},
        {"uPointLightPositions", kLocPointLightPositions},
        {"uPointLightColors", kLocPointLightColors},
        {"uPointLightCount", kLocPointLightCount},
        {"uCameraPosition", kLocCameraPosition},
        {"uFogColor", kLocFogColor},
        {"uFogStart", kLocFogStart},
        {"uFogEnd", kLocFogEnd},
        {"uInverseViewProjection", kLocInverseViewProjection},
        {"uSkyZenith", kLocSkyZenith},
        {"uSkyHorizon", kLocSkyHorizon},
        {"uSkyGround", kLocSkyGround},
        {"uScene", kLocScene},
        {"uVignette", kLocVignette},
        {"uSaturation", kLocSaturation},
        {"uContrast", kLocContrast},
        {"uTint", kLocTint},
        {"uDepth", kLocDepth},
        {"uNear", kLocNear},
        {"uFar", kLocFar},
        {"uOutlineStart", kLocOutlineStart},
        {"uOutlineEnd", kLocOutlineEnd},
        {"uOutlineStrength", kLocOutlineStrength},
    }};
    for (const auto& [uniform, location] : kUniforms) {
        if (std::strcmp(uniform, name) == 0) {
            return location;
        }
    }
    return -1;
}
inline void APIENTRY fakeUniform1i(GLint location, GLint v0) {
    if (location == kLocDepth) {
        g.lastDepthUnit = v0;
    }
    if (location == kLocBrightnessZoneCount) {
        g.brightnessZoneCounts.push_back(v0);
    }
    if (location == kLocPointLightCount) {
        g.pointLightCounts.push_back(v0);
    }
}
inline void APIENTRY fakeUniform1f(GLint location, GLfloat v0) {
    // The post pass's settings are kept apart, so `floats` stays the objects program's.
    if (location == kLocVignette) {
        g.lastVignette = v0;
    } else if (location == kLocSaturation) {
        g.lastSaturation = v0;
    } else if (location == kLocContrast) {
        g.lastContrast = v0;
    } else if (location == kLocNear) {
        g.lastNear = v0;
    } else if (location == kLocFar) {
        g.lastFar = v0;
    } else if (location == kLocOutlineStart) {
        g.lastOutlineStart = v0;
    } else if (location == kLocOutlineEnd) {
        g.lastOutlineEnd = v0;
    } else if (location == kLocOutlineStrength) {
        g.lastOutline = v0;
    } else {
        g.floats.emplace_back(location, v0);
    }
}
inline void APIENTRY fakeUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
    if (location == kLocCameraPosition) {
        g.lastCameraPosition = math::Vec3(v0, v1, v2);
    }
    if (location == kLocFogColor) {
        g.lastFogColor = math::Vec3(v0, v1, v2);
    }
    if (location == kLocSkyZenith) {
        g.lastSkyZenith = math::Vec3(v0, v1, v2);
    }
    if (location == kLocSkyHorizon) {
        g.lastSkyHorizon = math::Vec3(v0, v1, v2);
    }
    if (location == kLocSkyGround) {
        g.lastSkyGround = math::Vec3(v0, v1, v2);
    }
    if (location == kLocTint) {
        g.lastTint = math::Vec3(v0, v1, v2);
    }
}
inline void APIENTRY fakeUniform3fv(GLint location, GLsizei count, const GLfloat* value) {
    if (location == kLocBrightnessZones) {
        g.brightnessZoneUpload =
            std::min(static_cast<std::size_t>(count), g.brightnessZones.size());
        for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
            g.brightnessZones[i] = math::Vec3(value[3 * i], value[(3 * i) + 1], value[(3 * i) + 2]);
        }
    }
    if (location == kLocPointLightColors) {
        const auto n = std::min(static_cast<std::size_t>(count), g.pointLightColors.size());
        for (std::size_t i = 0; i < n; ++i) {
            g.pointLightColors[i] =
                math::Vec3(value[3 * i], value[(3 * i) + 1], value[(3 * i) + 2]);
        }
    }
}
inline void APIENTRY fakeUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    if (location == kLocPointLightPositions) {
        g.pointLightUpload =
            std::min(static_cast<std::size_t>(count), g.pointLightPositions.size());
        for (std::size_t i = 0; i < g.pointLightUpload; ++i) {
            g.pointLightPositions[i] = math::Vec4(value[4 * i], value[(4 * i) + 1],
                                                  value[(4 * i) + 2], value[(4 * i) + 3]);
        }
    }
}
inline void APIENTRY fakeUniformMatrix4fv(GLint location, GLsizei /*count*/,
                                          GLboolean /*transpose*/, const GLfloat* value) {
    if (location == kLocModel) {
        math::Mat4 m;
        std::copy_n(value, m.m.size(), m.m.begin());
        g.modelMatrices.push_back(m);
    }
    if (location == kLocInverseViewProjection) {
        std::copy_n(value, g.lastInverseViewProjection.m.size(),
                    g.lastInverseViewProjection.m.begin());
    }
}

// --- texture stand-ins.
inline void APIENTRY fakeGenTextures(GLsizei n, GLuint* textures) {
    genIds(n, textures, g.liveTextures);
}
inline void APIENTRY fakeDeleteTextures(GLsizei n, const GLuint* textures) {
    deleteIds(n, textures, g.liveTextures);
}
// --- framebuffer stand-ins (M4.6): every framebuffer is complete.
inline void APIENTRY fakeGenFramebuffers(GLsizei n, GLuint* framebuffers) {
    genIds(n, framebuffers, g.liveFramebuffers);
}
inline void APIENTRY fakeDeleteFramebuffers(GLsizei n, const GLuint* framebuffers) {
    deleteIds(n, framebuffers, g.liveFramebuffers);
}
inline void APIENTRY fakeBindFramebuffer(GLenum /*target*/, GLuint framebuffer) {
    g.boundFramebuffer = framebuffer;
}
inline void APIENTRY fakeFramebufferTexture2D(GLenum /*target*/, GLenum /*attachment*/,
                                              GLenum /*textarget*/, GLuint /*texture*/,
                                              GLint /*level*/) {}
inline GLenum APIENTRY fakeCheckFramebufferStatus(GLenum /*target*/) {
    return GL_FRAMEBUFFER_COMPLETE;
}
inline void APIENTRY fakeActiveTexture(GLenum /*unit*/) {}
inline void APIENTRY fakeBindTexture(GLenum /*target*/, GLuint /*texture*/) {}
inline void APIENTRY fakePixelStorei(GLenum /*pname*/, GLint /*param*/) {}
inline void APIENTRY fakeTexImage2D(GLenum /*target*/, GLint /*level*/, GLint /*internalFormat*/,
                                    GLsizei /*width*/, GLsizei /*height*/, GLint /*border*/,
                                    GLenum /*format*/, GLenum /*type*/, const void* /*pixels*/) {}
inline void APIENTRY fakeTexParameteri(GLenum /*target*/, GLenum /*pname*/, GLint /*param*/) {}

// --- mesh stand-ins.
inline void APIENTRY fakeGenVertexArrays(GLsizei n, GLuint* arrays) {
    genIds(n, arrays, g.liveVaos);
}
inline void APIENTRY fakeDeleteVertexArrays(GLsizei n, const GLuint* arrays) {
    deleteIds(n, arrays, g.liveVaos);
}
inline void APIENTRY fakeBindVertexArray(GLuint array) {
    g.boundVao = array;
    if (array != 0) {
        ++g.vaoBinds;
    }
}
inline void APIENTRY fakeGenBuffers(GLsizei n, GLuint* buffers) {
    genIds(n, buffers, g.liveBuffers);
}
inline void APIENTRY fakeDeleteBuffers(GLsizei n, const GLuint* buffers) {
    deleteIds(n, buffers, g.liveBuffers);
}
inline void APIENTRY fakeBindBuffer(GLenum /*target*/, GLuint /*buffer*/) {}
inline void APIENTRY fakeBufferData(GLenum /*target*/, GLsizeiptr /*size*/, const void* /*data*/,
                                    GLenum /*usage*/) {}
inline void APIENTRY fakeVertexAttribPointer(GLuint /*index*/, GLint /*size*/, GLenum /*type*/,
                                             GLboolean /*normalized*/, GLsizei /*stride*/,
                                             const void* /*pointer*/) {}
inline void APIENTRY fakeEnableVertexAttribArray(GLuint /*index*/) {}
inline void APIENTRY fakeDrawElements(GLenum /*mode*/, GLsizei /*count*/, GLenum /*type*/,
                                      const void* /*indices*/) {
    ++g.drawCalls;
    ++g.drawsThisFrame;
    g.drawVaos.push_back(g.boundVao);
    if (g.boundFramebuffer == 0) {
        ++g.drawsToWindow;
        g.overlayDrawsBeforePost += g.postDrawsThisFrame == 0 ? 1 : 0;
    } else {
        ++g.drawsToTarget;
        ++g.drawsToTargetThisFrame;
    }
}
// The two full-screen triangles are the only DrawArrays: the sky into the target and the post
// pass onto the window. Counted apart, so drawCalls and drawVaos stay what the three submit
// lists drew.
inline void APIENTRY fakeDrawArrays(GLenum /*mode*/, GLint /*first*/, GLsizei /*count*/) {
    if (g.boundFramebuffer == 0) { // the post pass: the scene's picture onto the window
        ++g.postDraws;
        ++g.postDrawsThisFrame;
        g.postDrawsWithDepthTest += g.depthTest ? 1 : 0;
        g.postDrawsBeforeScene += g.drawsToTargetThisFrame == 0 ? 1 : 0;
        g.postProgram = g.currentProgram;
        return;
    }
    ++g.skyDraws;
    g.skyDrawsWithDepthTest += g.depthTest ? 1 : 0;
    g.skyDrawsAfterScene += g.drawsThisFrame > 0 ? 1 : 0;
    g.skyProgram = g.currentProgram;
}

// --- frame setup stand-ins.
inline void APIENTRY fakeViewport(GLint /*x*/, GLint /*y*/, GLsizei /*width*/, GLsizei /*height*/) {
}
inline void APIENTRY fakeClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat /*a*/) {
    g.lastClearColor = math::Vec3(r, gg, b);
}
inline void APIENTRY fakeClear(GLbitfield /*mask*/) {
    g.drawsThisFrame = 0; // beginFrame: a new frame's draws start here
    g.drawsToTargetThisFrame = 0;
    g.postDrawsThisFrame = 0;
    (g.boundFramebuffer == 0 ? g.clearsOfWindow : g.clearsOfTarget) += 1;
}
inline void APIENTRY fakeEnable(GLenum cap) {
    if (cap == GL_DEPTH_TEST) {
        g.depthTest = true;
    }
    if (cap == GL_BLEND) {
        g.blend = true;
    }
}
inline void APIENTRY fakeDisable(GLenum cap) {
    if (cap == GL_DEPTH_TEST) {
        g.depthTest = false;
    }
    if (cap == GL_BLEND) {
        g.blend = false;
    }
}
inline void APIENTRY fakeBlendFunc(GLenum sfactor, GLenum dfactor) {
    g.blendSource = sfactor;
    g.blendDestination = dfactor;
}
inline void APIENTRY fakeDepthMask(GLboolean flag) {
    g.depthMask = flag != GL_FALSE;
}
inline void APIENTRY fakePolygonMode(GLenum /*face*/, GLenum /*mode*/) {}
inline const GLubyte* APIENTRY fakeGetString(GLenum /*name*/) {
    static constexpr std::array<GLubyte, 5> kFake{'f', 'a', 'k', 'e', '\0'};
    return kFake.data();
}
inline GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR; // GL_CHECK drains this in Debug builds
}

// Fresh state and every entry of the loader table pointed at a stand-in.
inline void install() {
    g = State{};
    gl::ActiveTexture = &fakeActiveTexture;
    gl::AttachShader = &fakeAttachShader;
    gl::BindBuffer = &fakeBindBuffer;
    gl::BindFramebuffer = &fakeBindFramebuffer;
    gl::BindTexture = &fakeBindTexture;
    gl::BindVertexArray = &fakeBindVertexArray;
    gl::BlendFunc = &fakeBlendFunc;
    gl::BufferData = &fakeBufferData;
    gl::Clear = &fakeClear;
    gl::CheckFramebufferStatus = &fakeCheckFramebufferStatus;
    gl::ClearColor = &fakeClearColor;
    gl::CompileShader = &fakeCompileShader;
    gl::CreateProgram = &fakeCreateProgram;
    gl::CreateShader = &fakeCreateShader;
    gl::DeleteBuffers = &fakeDeleteBuffers;
    gl::DeleteProgram = &fakeDeleteProgram;
    gl::DeleteShader = &fakeDeleteShader;
    gl::DeleteFramebuffers = &fakeDeleteFramebuffers;
    gl::DeleteTextures = &fakeDeleteTextures;
    gl::DeleteVertexArrays = &fakeDeleteVertexArrays;
    gl::DepthMask = &fakeDepthMask;
    gl::DetachShader = &fakeDetachShader;
    gl::Disable = &fakeDisable;
    gl::DrawArrays = &fakeDrawArrays;
    gl::DrawElements = &fakeDrawElements;
    gl::Enable = &fakeEnable;
    gl::EnableVertexAttribArray = &fakeEnableVertexAttribArray;
    gl::GenBuffers = &fakeGenBuffers;
    gl::FramebufferTexture2D = &fakeFramebufferTexture2D;
    gl::GenFramebuffers = &fakeGenFramebuffers;
    gl::GenTextures = &fakeGenTextures;
    gl::GenVertexArrays = &fakeGenVertexArrays;
    gl::GetError = &fakeGetError;
    gl::GetProgramInfoLog = &fakeEmptyLog;
    gl::GetProgramiv = &fakeStatusOk;
    gl::GetShaderInfoLog = &fakeEmptyLog;
    gl::GetShaderiv = &fakeStatusOk;
    gl::GetString = &fakeGetString;
    gl::GetUniformLocation = &fakeGetUniformLocation;
    gl::LinkProgram = &fakeLinkProgram;
    gl::PixelStorei = &fakePixelStorei;
    gl::PolygonMode = &fakePolygonMode;
    gl::ShaderSource = &fakeShaderSource;
    gl::TexImage2D = &fakeTexImage2D;
    gl::TexParameteri = &fakeTexParameteri;
    gl::Uniform1f = &fakeUniform1f;
    gl::Uniform1i = &fakeUniform1i;
    gl::Uniform3f = &fakeUniform3f;
    gl::Uniform3fv = &fakeUniform3fv;
    gl::Uniform4fv = &fakeUniform4fv;
    gl::UniformMatrix4fv = &fakeUniformMatrix4fv;
    gl::UseProgram = &fakeUseProgram;
    gl::VertexAttribPointer = &fakeVertexAttribPointer;
    gl::Viewport = &fakeViewport;
}

} // namespace fakegl
