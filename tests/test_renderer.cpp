// M1.9: engine::Renderer through a fake GL table. The real shaders and palette from assets/
// go through the scripted ShaderProgram / Texture paths (compile and link always succeed here),
// meshes are tiny inline triangles, and the GL calls endFrame issues are recorded in order.
// M4.11: the frame opens with the sky, a full-screen triangle in its own program. It is the
// only DrawArrays, so the fake records it apart from the three lists' DrawElements.

#include "engine/camera.hpp"
#include "engine/gl/gl.hpp"
#include "engine/lighting.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh.hpp"
#include "engine/mesh_data.hpp"
#include "engine/renderer.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::BrightnessZone;
using engine::Camera;
using engine::FrameStats;
using engine::Mesh;
using engine::MeshData;
using engine::PointLight;
using engine::Renderer;
using engine::UiQuad;
using math::Mat4;
using math::Vec3;

namespace Catch {
template <>
struct StringMaker<Mat4> {
    static std::string convert(const Mat4& m) {
        std::ostringstream out;
        for (int r = 0; r < 4; ++r) {
            out << "\n  [";
            for (int c = 0; c < 4; ++c) {
                out << (c > 0 ? ", " : "") << m.at(r, c);
            }
            out << "]";
        }
        return out.str();
    }
};
} // namespace Catch

namespace {

// ------------------------------------------------------------------ fake GL
// Uniform locations the fake driver hands out for the names objects.vert / objects.frag and
// sky.vert / sky.frag declare; one table for both programs.
constexpr GLint kLocPalette = 0;
constexpr GLint kLocViewProjection = 1;
constexpr GLint kLocLightDirection = 2;
constexpr GLint kLocModel = 3;
constexpr GLint kLocNormal = 4;
constexpr GLint kLocEmissiveLightMask = 5;
constexpr GLint kLocBrightnessZones = 6;
constexpr GLint kLocBrightnessZoneCount = 7;
constexpr GLint kLocPointLightPositions = 8;
constexpr GLint kLocPointLightColors = 9;
constexpr GLint kLocPointLightCount = 10;
constexpr GLint kLocCameraPosition = 11;
constexpr GLint kLocFogColor = 12;
constexpr GLint kLocFogStart = 13;
constexpr GLint kLocFogEnd = 14;
constexpr GLint kLocInverseViewProjection = 15;
constexpr GLint kLocSkyZenith = 16;
constexpr GLint kLocSkyHorizon = 17;
constexpr GLint kLocSkyGround = 18;
// post.frag (M4.6).
constexpr GLint kLocScene = 19;
constexpr GLint kLocVignette = 20;
constexpr GLint kLocSaturation = 21;
constexpr GLint kLocContrast = 22;
constexpr GLint kLocTint = 23;
// post.frag's outline (M4.6c).
constexpr GLint kLocDepth = 24;
constexpr GLint kLocNear = 25;
constexpr GLint kLocFar = 26;
constexpr GLint kLocOutlineStart = 27;
constexpr GLint kLocOutlineEnd = 28;
constexpr GLint kLocOutlineStrength = 29;
// ui.vert / ui.frag (M4.17a).
constexpr GLint kLocUiProjection = 30;
constexpr GLint kLocUiRect = 31;
constexpr GLint kLocUiFillLeft = 32;
constexpr GLint kLocUiFillRight = 33;
constexpr GLint kLocUiBorder = 34;
constexpr GLint kLocUiCut = 35;
constexpr GLint kLocUiBorderWidth = 36;
constexpr GLint kLocUiRadius = 37;
constexpr GLint kLocUiPixel = 38;
// The glyph mode (M4.17b).
constexpr GLint kLocUiFontMap = 39;
constexpr GLint kLocUiSource = 40;
constexpr GLint kLocUiCell = 41;
constexpr GLint kLocUiSpread = 42;
constexpr GLint kLocUiWeight = 43;

// True for the three sky colors: recorded apart, so `vec3s` stays the objects program's.
constexpr bool isSkyColor(GLint location) {
    return location >= kLocSkyZenith && location <= kLocSkyGround;
}
// True for the post pass's settings (M4.6, M4.6c), recorded apart for the same reason. The two
// samplers are ints and stay in `ints`.
constexpr bool isPostSetting(GLint location) {
    return (location >= kLocVignette && location <= kLocTint) ||
           (location >= kLocNear && location <= kLocOutlineStrength);
}

// True for the interface pass's floats, vec4s and ints (M4.17a, M4.17b), recorded apart too. Its
// projection is a matrix and stays in `mat4s`.
constexpr bool isUiSetting(GLint location) {
    return location >= kLocUiRect && location <= kLocUiWeight;
}

// One upload of an interface setting: a float or an int, or a vec4's four.
struct UiUpload {
    GLint location;
    std::array<float, 4> value; // a float or an int setting fills the first
    GLuint program;             // current when it was uploaded
    std::size_t draws;          // DrawElements calls recorded before it: which draw it is for
};

// One upload of a post setting: a float, or the tint's three.
struct PostUpload {
    GLint location;
    std::array<float, 3> value; // a float setting fills the first
    GLuint program;             // current when it was uploaded
};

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

// One DrawArrays call: a full-screen triangle, the sky's into the target or the post pass's
// onto the window.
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
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// --- shader stand-ins: every compile and link succeeds, nineteen known uniform names.
GLuint APIENTRY fakeCreateShader(GLenum /*type*/) {
    return g.nextId++;
}
void APIENTRY fakeShaderSource(GLuint /*shader*/, GLsizei /*count*/, const GLchar* const* /*s*/,
                               const GLint* /*length*/) {}
void APIENTRY fakeCompileShader(GLuint /*shader*/) {}
void APIENTRY fakeGetShaderiv(GLuint /*shader*/, GLenum pname, GLint* params) {
    *params = pname == GL_COMPILE_STATUS ? GL_TRUE : 0;
}
void APIENTRY fakeGetShaderInfoLog(GLuint /*shader*/, GLsizei bufSize, GLsizei* length,
                                   GLchar* infoLog) {
    if (bufSize > 0) {
        infoLog[0] = '\0';
    }
    if (length != nullptr) {
        *length = 0;
    }
}
void APIENTRY fakeDeleteShader(GLuint /*shader*/) {}
GLuint APIENTRY fakeCreateProgram() {
    const GLuint id = g.nextId++;
    g.livePrograms.insert(id);
    return id;
}
void APIENTRY fakeAttachShader(GLuint /*program*/, GLuint /*shader*/) {}
void APIENTRY fakeDetachShader(GLuint /*program*/, GLuint /*shader*/) {}
void APIENTRY fakeLinkProgram(GLuint /*program*/) {}
void APIENTRY fakeGetProgramiv(GLuint /*program*/, GLenum pname, GLint* params) {
    *params = pname == GL_LINK_STATUS ? GL_TRUE : 0;
}
void APIENTRY fakeGetProgramInfoLog(GLuint /*program*/, GLsizei bufSize, GLsizei* length,
                                    GLchar* infoLog) {
    fakeGetShaderInfoLog(0, bufSize, length, infoLog);
}
void APIENTRY fakeUseProgram(GLuint program) {
    g.currentProgram = program;
    g.trace.emplace_back("UseProgram");
}
void APIENTRY fakeDeleteProgram(GLuint program) {
    g.livePrograms.erase(program);
}
GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* name) {
    static const std::map<std::string, GLint> kLocations{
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
        {"uProjectionMatrix", kLocUiProjection},
        {"uRect", kLocUiRect},
        {"uFillLeft", kLocUiFillLeft},
        {"uFillRight", kLocUiFillRight},
        {"uBorder", kLocUiBorder},
        {"uCut", kLocUiCut},
        {"uBorderWidth", kLocUiBorderWidth},
        {"uRadius", kLocUiRadius},
        {"uPixel", kLocUiPixel},
        {"uFontMap", kLocUiFontMap},
        {"uSource", kLocUiSource},
        {"uCell", kLocUiCell},
        {"uSpread", kLocUiSpread},
        {"uWeight", kLocUiWeight},
    };
    const auto it = kLocations.find(name);
    return it == kLocations.end() ? -1 : it->second;
}
void APIENTRY fakeUniform1i(GLint location, GLint v0) {
    if (isUiSetting(location)) { // the atlas' sampler and a quad's source: `ints` stays the others'
        g.uiUploads.push_back({.location = location,
                               .value = {static_cast<float>(v0), 0.0F, 0.0F, 0.0F},
                               .program = g.currentProgram,
                               .draws = g.draws.size()});
    } else {
        g.ints.emplace_back(location, v0);
    }
    g.trace.emplace_back("Uniform1i " + std::to_string(location));
}
void APIENTRY fakeUniform1f(GLint location, GLfloat v0) {
    if (isPostSetting(location)) {
        g.postUploads.push_back(
            {.location = location, .value = {v0, 0.0F, 0.0F}, .program = g.currentProgram});
    } else if (isUiSetting(location)) {
        g.uiUploads.push_back({.location = location,
                               .value = {v0, 0.0F, 0.0F, 0.0F},
                               .program = g.currentProgram,
                               .draws = g.draws.size()});
    } else {
        g.floats.emplace_back(location, v0);
    }
    g.trace.emplace_back("Uniform1f " + std::to_string(location));
}
void APIENTRY fakeUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
    if (isPostSetting(location)) {
        g.postUploads.push_back(
            {.location = location, .value = {v0, v1, v2}, .program = g.currentProgram});
    } else {
        (isSkyColor(location) ? g.skyColors : g.vec3s)
            .emplace_back(location, std::array<float, 3>{v0, v1, v2});
    }
    g.trace.emplace_back("Uniform3f " + std::to_string(location));
}
void APIENTRY fakeUniform3fv(GLint location, GLsizei count, const GLfloat* value) {
    const auto n = static_cast<std::size_t>(count);
    std::vector<std::array<float, 3>> values;
    values.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        values.push_back({value[3 * i], value[(3 * i) + 1], value[(3 * i) + 2]});
    }
    g.vec3Arrays.emplace_back(location, std::move(values));
    g.trace.emplace_back("Uniform3fv " + std::to_string(location));
}
void APIENTRY fakeUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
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
void APIENTRY fakeUniformMatrix4fv(GLint location, GLsizei count, GLboolean /*transpose*/,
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
void APIENTRY fakeGenTextures(GLsizei n, GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        textures[i] = g.nextId++;
        g.liveTextures.insert(textures[i]);
    }
}
void APIENTRY fakeDeleteTextures(GLsizei n, const GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveTextures.erase(textures[i]);
    }
}
void APIENTRY fakeGenFramebuffers(GLsizei n, GLuint* framebuffers) {
    for (GLsizei i = 0; i < n; ++i) {
        framebuffers[i] = g.nextId++;
        g.liveFramebuffers.insert(framebuffers[i]);
    }
}
void APIENTRY fakeDeleteFramebuffers(GLsizei n, const GLuint* framebuffers) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveFramebuffers.erase(framebuffers[i]);
    }
}
void APIENTRY fakeBindFramebuffer(GLenum /*target*/, GLuint framebuffer) {
    g.boundFramebuffer = framebuffer;
    g.trace.emplace_back("BindFramebuffer " + std::to_string(framebuffer));
}
void APIENTRY fakeFramebufferTexture2D(GLenum /*target*/, GLenum /*attachment*/,
                                       GLenum /*textarget*/, GLuint /*texture*/, GLint /*level*/) {}
GLenum APIENTRY fakeCheckFramebufferStatus(GLenum /*target*/) {
    return GL_FRAMEBUFFER_COMPLETE;
}
void APIENTRY fakeActiveTexture(GLenum unit) {
    g.activeUnit = unit;
}
void APIENTRY fakeBindTexture(GLenum /*target*/, GLuint texture) {
    g.boundTexture = texture;
    g.textureBinds.emplace_back(g.activeUnit, texture);
    g.trace.emplace_back("BindTexture");
}
void APIENTRY fakePixelStorei(GLenum /*pname*/, GLint /*param*/) {}
void APIENTRY fakeTexImage2D(GLenum /*target*/, GLint /*level*/, GLint internalFormat,
                             GLsizei /*width*/, GLsizei /*height*/, GLint /*border*/,
                             GLenum /*format*/, GLenum /*type*/, const void* /*pixels*/) {
    if (!g.textureBinds.empty()) { // the texture bound last is the one being filled
        g.textureFormats[g.textureBinds.back().second] = internalFormat;
    }
}
void APIENTRY fakeTexParameteri(GLenum /*target*/, GLenum pname, GLint param) {
    if (pname == GL_TEXTURE_MIN_FILTER) {
        g.minFilters[g.boundTexture] = param;
    } else if (pname == GL_TEXTURE_MAG_FILTER) {
        g.magFilters[g.boundTexture] = param;
    }
}

// --- mesh stand-ins.
void APIENTRY fakeGenVertexArrays(GLsizei n, GLuint* arrays) {
    for (GLsizei i = 0; i < n; ++i) {
        arrays[i] = g.nextId++;
    }
}
void APIENTRY fakeBindVertexArray(GLuint array) {
    g.boundVao = array;
    g.vaoBinds.push_back(array);
    g.vaoBindPrograms.push_back(g.currentProgram);
    g.trace.emplace_back("BindVertexArray " + std::to_string(array));
}
void APIENTRY fakeGenBuffers(GLsizei n, GLuint* buffers) {
    for (GLsizei i = 0; i < n; ++i) {
        buffers[i] = g.nextId++;
    }
}
void APIENTRY fakeBindBuffer(GLenum /*target*/, GLuint /*buffer*/) {}
void APIENTRY fakeBufferData(GLenum /*target*/, GLsizeiptr /*size*/, const void* /*data*/,
                             GLenum /*usage*/) {}
void APIENTRY fakeVertexAttribPointer(GLuint /*index*/, GLint /*size*/, GLenum /*type*/,
                                      GLboolean /*normalized*/, GLsizei /*stride*/,
                                      const void* /*pointer*/) {}
void APIENTRY fakeEnableVertexAttribArray(GLuint /*index*/) {}
void APIENTRY fakeDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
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
void APIENTRY fakeDrawArrays(GLenum mode, GLint first, GLsizei count) {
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
void APIENTRY fakeDeleteBuffers(GLsizei /*n*/, const GLuint* /*buffers*/) {}
void APIENTRY fakeDeleteVertexArrays(GLsizei /*n*/, const GLuint* /*arrays*/) {}

// --- frame setup stand-ins.
void APIENTRY fakeViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    g.viewports.push_back({x, y, width, height});
    g.trace.emplace_back("Viewport");
}
void APIENTRY fakeClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) {
    g.clearColors.push_back({r, gg, b, a});
    g.trace.emplace_back("ClearColor");
}
void APIENTRY fakeClear(GLbitfield mask) {
    g.clears.push_back(mask);
    g.clearFramebuffers.push_back(g.boundFramebuffer);
    g.clearsWithDepthMaskOff += g.depthMask ? 0 : 1;
    g.trace.emplace_back("Clear");
}
void APIENTRY fakeEnable(GLenum cap) {
    g.enabled.insert(cap);
    g.trace.emplace_back("Enable " + std::to_string(cap));
}
void APIENTRY fakeDisable(GLenum cap) {
    g.enabled.erase(cap);
    g.trace.emplace_back("Disable " + std::to_string(cap));
}
void APIENTRY fakeBlendFunc(GLenum sfactor, GLenum dfactor) {
    g.blendSource = sfactor;
    g.blendDestination = dfactor;
}
void APIENTRY fakeDepthMask(GLboolean flag) {
    g.depthMask = flag != GL_FALSE;
}
void APIENTRY fakePolygonMode(GLenum /*face*/, GLenum mode) {
    g.trace.emplace_back(mode == GL_LINE ? "PolygonMode LINE" : "PolygonMode FILL");
}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR; // GL_CHECK drains this in Debug builds
}

void installFakeGl() {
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

// ------------------------------------------------------------------ helpers
constexpr float kTol = 1e-4F;

constexpr Vec3 v3(float x, float y, float z) noexcept {
    return Vec3(x, y, z);
}

bool approxEq(const Mat4& a, const std::array<float, 16>& b, float tol = kTol) {
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (std::fabs(a.m[i] - b[i]) > tol) {
            return false;
        }
    }
    return true;
}

Mat4 asMat4(const std::array<float, 16>& m) {
    Mat4 out;
    out.m = m;
    return out;
}

// A one-triangle mesh; `indexCount` tells meshes apart in the recorded draws.
MeshData triangle(std::uint32_t copies) {
    MeshData data;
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

// `opaque` then `blended` triangles in one index buffer, as parseObj leaves a mesh with faces
// after `usemtl glass` (M4.12).
MeshData glazed(std::uint32_t opaque, std::uint32_t blended) {
    MeshData data = triangle(opaque + blended);
    data.blendedIndexCount = std::size_t{3} * blended;
    return data;
}

// Renderer is move-only and has no default constructor, so no value_or: abort on the failure
// path instead of leaving an unchecked optional access for clang-tidy to flag.
Renderer makeRenderer(const fs::path& root) {
    std::optional<Renderer> renderer = Renderer::create(root);
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

std::vector<Mat4> uploadsAt(GLint location) {
    std::vector<Mat4> out;
    for (const auto& [loc, m] : g.mat4s) {
        if (loc == location) {
            out.push_back(asMat4(m));
        }
    }
    return out;
}

// The VAO binds of the three submit lists: every BindVertexArray of the frame but those of the
// renderer's own meshes. Its triangle: the sky's pair (the triangle, then 0), which opens
// endFrame, and the post pass's bind of it between the lit list and the overlays. Its unit quad
// (M4.17a): the interface pass's pair (the quad, then 0), made with the interface program
// current, between the wireframes and the HUD glyphs.
std::vector<GLuint> listVaoBinds() {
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

std::size_t countTrace(const std::string& prefix) {
    return static_cast<std::size_t>(std::ranges::count_if(
        g.trace, [&](const std::string& s) { return s.starts_with(prefix); }));
}

struct Scene {
    Renderer renderer;
    Mesh a;
    Mesh b;
    Camera camera;
};

// Mesh construction binds and unbinds VAOs: start a frame's recording clean.
void clearRecording() {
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
    g.ints.clear();
    g.vec3Arrays.clear();
    g.vec4Arrays.clear();
    g.textureBinds.clear();
}

Scene makeScene() {
    const fs::path root = platform::fs::assetRoot();
    Scene s{
        .renderer = makeRenderer(root),
        .a = Mesh(triangle(1)),
        .b = Mesh(triangle(2)),
        .camera = Camera{},
    };
    clearRecording();
    return s;
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Renderer>);
static_assert(!std::is_copy_assignable_v<Renderer>);
static_assert(std::is_nothrow_move_constructible_v<Renderer>);
static_assert(std::is_nothrow_move_assignable_v<Renderer>);

// ------------------------------------------------------------------ create
TEST_CASE("Renderer::create loads four shader programs, the palette, the mask and the font atlas",
          "[engine][renderer][assets]") {
    installFakeGl();
    const fs::path root = platform::fs::assetRoot();

    SECTION("from the real asset root") {
        const std::optional<Renderer> renderer = Renderer::create(root);
        CHECK(renderer.has_value());
        CHECK(g.livePrograms.size() == 4); // objects + sky + post + ui
        CHECK(g.liveTextures.size() == 3); // palette + emissive light mask + font atlas
        CHECK(g.liveFramebuffers.empty()); // the target waits for the first frame's size
    }
    SECTION("fails cleanly when the assets are missing") {
        const std::optional<Renderer> renderer = Renderer::create(root / "does_not_exist");
        CHECK_FALSE(renderer.has_value());
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the emissive mask is missing, naming it") {
        // A root with the shaders and the palette, but no images/emissive_light_mask.bmp: the
        // program and the palette texture made before the failure must be released again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
                                 "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag",
                                 "shaders/ui.vert", "shaders/ui.frag", "images/palette.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("emissive_light_mask.bmp") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the sky shaders are missing, naming one") {
        // The objects program is linked before the sky pair is found missing: it must go again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag",
                                 "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("sky.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the post shaders are missing, naming one") {
        // The objects and sky programs are linked before the post pair is found missing.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file :
             {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
              "shaders/sky.frag", "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("post.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the interface shaders are missing, naming one") {
        // M4.17a: the objects, sky and post programs are linked before the ui pair is found
        // missing.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
                                 "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag",
                                 "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("ui.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the font atlas is missing, naming it") {
        // M4.17b: the four programs and two textures made before the failure must go again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file :
             {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
              "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag", "shaders/ui.vert",
              "shaders/ui.frag", "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("ui.bmp") != std::string::npos);
        CHECK(std::ranges::count(err.str(), '\n') == 1); // loadBmp's line and no second one
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("releases its GL objects when destroyed") {
        {
            const std::optional<Renderer> renderer = Renderer::create(root);
            REQUIRE(renderer.has_value());
        }
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
}

// ------------------------------------------------------------------ beginFrame
TEST_CASE("beginFrame sets up the frame and remembers the camera", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    s.camera.position = v3(0, 3, 8);

    SECTION("viewport, the horizon as clear color, clear, depth test and culling") {
        // The sky covers every pixel; the clear color is its horizon, so a frame whose sky
        // program failed to reload still shows the fog color and not garbage.
        s.renderer.setSky({.zenith = v3(0.9F, 0.8F, 0.7F),
                           .horizon = v3(0.1F, 0.2F, 0.3F),
                           .ground = v3(0.6F, 0.5F, 0.4F)});
        s.renderer.beginFrame(1280, 720, s.camera);

        REQUIRE(g.viewports.size() == 1);
        CHECK(g.viewports[0] == std::array<GLint, 4>{0, 0, 1280, 720});
        REQUIRE(g.clearColors.size() == 1);
        CHECK(g.clearColors[0] == std::array<float, 4>{0.1F, 0.2F, 0.3F, 1.0F});
        REQUIRE(g.clears.size() == 1);
        CHECK((g.clears[0] & GL_COLOR_BUFFER_BIT) != 0U);
        CHECK((g.clears[0] & GL_DEPTH_BUFFER_BIT) != 0U);
        CHECK(g.enabled.contains(GL_DEPTH_TEST));
        CHECK(g.enabled.contains(GL_CULL_FACE));
        // ClearColor must come before Clear or the new color applies next frame only.
        const auto clearColorAt = std::ranges::find(g.trace, "ClearColor");
        const auto clearAt = std::ranges::find(g.trace, "Clear");
        CHECK(clearColorAt < clearAt);
    }
    SECTION("the uploaded view-projection matches the camera at the framebuffer's aspect") {
        s.renderer.beginFrame(1600, 900, s.camera);
        (void)s.renderer.endFrame();
        const std::vector<Mat4> vp = uploadsAt(kLocViewProjection);
        REQUIRE(vp.size() == 2); // the camera for the world, then the HUD canvas
        CHECK(approxEq(s.camera.viewProjection(1600.0F / 900.0F), vp[0].m));
    }
    SECTION("a 0 x 0 framebuffer (minimised window) draws nothing and keeps the aspect sane") {
        // M4.6: there is no target of that size to draw into, so the frame is skipped whole.
        s.renderer.beginFrame(0, 0, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.drawCalls == 0);
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.empty());
        CHECK(g.postDraws.empty());
        CHECK(uploadsAt(kLocViewProjection).empty());
        CHECK(s.renderer.hudWidth() == Renderer::kHudHeight); // aspect 1, not a division by 0
    }
}

// ------------------------------------------------------------------ submit + endFrame
TEST_CASE("endFrame draws every submitted item grouped by mesh", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const GLuint vaoA = s.a.vao();
    const GLuint vaoB = s.b.vao();
    REQUIRE(vaoA != vaoB);

    const Mat4 mA0 = math::translate(v3(-2, 0, 0));
    const Mat4 mB0 = math::translate(v3(0, 0, -5));
    const Mat4 mA1 = math::translate(v3(2, 0, 0));
    const Mat4 mB1 = math::translate(v3(0, 0, -10));

    s.renderer.beginFrame(1280, 720, s.camera);
    s.renderer.submitMesh(s.b, mB0); // interleaved on purpose
    s.renderer.submitMesh(s.a, mA0);
    s.renderer.submitMesh(s.b, mB1);
    s.renderer.submitMesh(s.a, mA1);
    const FrameStats stats = s.renderer.endFrame();

    SECTION("stats: four submits, four draws, one VAO bind per mesh") {
        CHECK(stats.submitted == 4);
        CHECK(stats.drawCalls == 4);
        CHECK(stats.vaoBinds == 2);
        CHECK(s.renderer.lastFrameStats().submitted == stats.submitted);
        CHECK(s.renderer.lastFrameStats().drawCalls == stats.drawCalls);
        CHECK(s.renderer.lastFrameStats().vaoBinds == stats.vaoBinds);
    }
    SECTION("the GL trace: each VAO bound once, draws grouped, VAO unbound at the end") {
        REQUIRE(g.draws.size() == 4);
        // Sorted by VAO id, so the mesh created first comes first.
        CHECK(g.draws[0].vao == vaoA);
        CHECK(g.draws[1].vao == vaoA);
        CHECK(g.draws[2].vao == vaoB);
        CHECK(g.draws[3].vao == vaoB);
        for (const DrawCall& d : g.draws) {
            CHECK(d.mode == GL_TRIANGLES);
            CHECK(d.type == GL_UNSIGNED_INT);
        }
        CHECK(g.draws[0].count == s.a.indexCount());
        CHECK(g.draws[2].count == s.b.indexCount());
        CHECK(listVaoBinds() == std::vector<GLuint>{vaoA, vaoB, 0});
        CHECK(g.boundVao == 0);
    }
    SECTION("per-draw uniforms follow the sorted order; normal matrices match the models") {
        const std::vector<Mat4> models = uploadsAt(kLocModel);
        const std::vector<Mat4> normals = uploadsAt(kLocNormal);
        REQUIRE(models.size() == 4);
        REQUIRE(normals.size() == 4);
        // Both A items first (in their submit order), then both B items.
        CHECK(approxEq(mA0, models[0].m));
        CHECK(approxEq(mA1, models[1].m));
        CHECK(approxEq(mB0, models[2].m));
        CHECK(approxEq(mB1, models[3].m));
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(approxEq(math::normalMatrix(models[i]), normals[i].m));
        }
        // Each model matrix is uploaded before its draw call.
        const auto firstDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(vaoA));
        const auto firstModel =
            std::ranges::find(g.trace, "UniformMatrix4fv " + std::to_string(kLocModel));
        CHECK(firstModel < firstDraw);
    }
    SECTION("per-frame uniforms and both textures are set once, after use()") {
        // The sky program, the objects program, the post program, the objects program again for
        // the wireframes, the interface program (M4.17a) and the objects program for the HUD.
        CHECK(countTrace("UseProgram") == 6);
        CHECK(uploadsAt(kLocViewProjection).size() == 2); // world camera + HUD canvas
        // Three vec3s: the light direction, the eye for the fog and the fog color.
        REQUIRE(g.vec3s.size() == 3);
        CHECK(g.vec3s[0].first == kLocLightDirection);
        CHECK(g.vec3s[0].second == std::array<float, 3>{engine::kDefaultLight.direction.x,
                                                        engine::kDefaultLight.direction.y,
                                                        engine::kDefaultLight.direction.z});
        CHECK(g.vec3s[1].first == kLocCameraPosition);
        CHECK(g.vec3s[2].first == kLocFogColor);
        // The palette on unit 0 and the emissive light mask on unit 1: each sampler uniform
        // names its unit and each unit holds a different texture.
        // The two samplers once each; the zone and light counts twice each (the solids, then 0
        // for the overlays); and the post pass's scene and depth samplers.
        REQUIRE(g.ints.size() == 8);
        CHECK(std::ranges::count(g.ints, std::pair<GLint, int>{kLocPalette, 0}) == 1);
        CHECK(std::ranges::count(g.ints, std::pair<GLint, int>{kLocEmissiveLightMask, 1}) == 1);
        // What a unit holds when the frame ends is its last bind: the target's two textures are
        // bound once when it is made, on whichever unit was active.
        const auto onUnit = [](GLenum unit) {
            return std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                        [unit](const auto& bind) { return bind.first == unit; });
        };
        const auto palette = onUnit(GL_TEXTURE0);
        const auto mask = onUnit(GL_TEXTURE1);
        REQUIRE(palette != g.textureBinds.rend());
        REQUIRE(mask != g.textureBinds.rend());
        CHECK(palette->second != mask->second);
        CHECK(g.liveTextures.contains(palette->second));
        CHECK(g.liveTextures.contains(mask->second));
        // use() precedes every uniform upload and the texture bind (beginFrame's setup calls
        // come first in the trace, which is fine). The objects program's use() is the second
        // one, after the sky's draw, and its first uniform follows it.
        const auto useAt = std::ranges::find(g.trace, "UseProgram");
        const auto firstUniform = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("Uniform"); });
        CHECK(useAt < firstUniform);
        const auto objectsUseAt = std::find(useAt + 1, g.trace.end(), "UseProgram");
        REQUIRE(objectsUseAt != g.trace.end());
        const auto skyDrawAt = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("DrawArrays"); });
        CHECK(skyDrawAt < objectsUseAt);
        CHECK(objectsUseAt <
              std::ranges::find(g.trace, "Uniform1i " + std::to_string(kLocPalette)));
        CHECK(std::find(objectsUseAt, g.trace.end(), "BindTexture") != g.trace.end());
    }
}

TEST_CASE("setFog: the solids get the fog, the overlays none, the color is the sky's horizon",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kNoFog == 1.0e9F);
    // Every Uniform1f upload at `loc`, in call order.
    const auto floatsAt = [](GLint loc) {
        std::vector<float> out;
        for (const auto& [location, value] : g.floats) {
            if (location == loc) {
                out.push_back(value);
            }
        }
        return out;
    };

    SECTION("no fog by default: every pass uploads kNoFog twice") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(floatsAt(kLocFogStart) == std::vector<float>{Renderer::kNoFog, Renderer::kNoFog});
        CHECK(floatsAt(kLocFogEnd) == std::vector<float>{Renderer::kNoFog, Renderer::kNoFog});
    }
    SECTION("setFog is the solids' pass; the wireframe and HUD passes get kNoFog") {
        s.renderer.setFog(35.0F, 75.0F);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.a, Mat4::identity());
        s.renderer.submitHud(s.b, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(floatsAt(kLocFogStart) == std::vector<float>{35.0F, Renderer::kNoFog});
        CHECK(floatsAt(kLocFogEnd) == std::vector<float>{75.0F, Renderer::kNoFog});
        // The fog is set before the first solid draw, and cleared between it and the wireframe.
        const auto firstDraw = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("DrawElements"); });
        const auto fogEnd = std::ranges::find(g.trace, "Uniform1f " + std::to_string(kLocFogEnd));
        const auto noFog =
            std::find(fogEnd + 1, g.trace.end(), "Uniform1f " + std::to_string(kLocFogEnd));
        const auto lineMode = std::ranges::find(g.trace, "PolygonMode " + std::to_string(GL_LINE));
        REQUIRE(noFog != g.trace.end());
        CHECK(fogEnd < firstDraw);
        CHECK(firstDraw < noFog);
        CHECK(noFog < lineMode);
    }
    SECTION("the fog color is the sky's horizon, and the eye is the camera's") {
        s.renderer.setSky({.zenith = v3(0.9F, 0.8F, 0.7F),
                           .horizon = v3(0.2F, 0.3F, 0.4F),
                           .ground = v3(0.6F, 0.5F, 0.4F)});
        s.camera.position = v3(1.0F, 2.5F, -40.0F);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        const auto find = [](GLint loc) {
            return std::ranges::find_if(g.vec3s, [loc](const auto& v) { return v.first == loc; });
        };
        REQUIRE(find(kLocFogColor) != g.vec3s.end());
        REQUIRE(find(kLocCameraPosition) != g.vec3s.end());
        CHECK(find(kLocFogColor)->second == std::array<float, 3>{0.2F, 0.3F, 0.4F});
        CHECK(find(kLocCameraPosition)->second == std::array<float, 3>{1.0F, 2.5F, -40.0F});
    }
    SECTION("setFog is read every frame, like the sky") {
        s.renderer.setFog(10.0F, 20.0F);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        s.renderer.setFog(30.0F, 60.0F);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const std::vector<float> starts = floatsAt(kLocFogStart);
        REQUIRE(starts.size() == 4);
        CHECK(starts[0] == 10.0F);
        CHECK(starts[2] == 30.0F);
    }
}

TEST_CASE("Renderer frames are independent", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    SECTION("an empty frame still clears and draws nothing") {
        s.renderer.beginFrame(800, 600, s.camera);
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.submitted == 0);
        CHECK(stats.drawCalls == 0);
        CHECK(stats.vaoBinds == 0);
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.size() == 1); // nothing submitted: the sky is still the whole picture
        CHECK(g.clears.size() == 1);
        CHECK(g.boundVao == 0);
    }
    SECTION("beginFrame discards what the previous frame submitted") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(s.b, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        CHECK(s.renderer.lastFrameStats().submitted == 3);

        s.renderer.beginFrame(800, 600, s.camera); // no endFrame in between
        CHECK(s.renderer.lastFrameStats().submitted == 0);
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.drawCalls == 0);
        CHECK(g.draws.empty());
    }
    SECTION("the light and the sky are read every frame") {
        s.renderer.setLight({.direction = math::normalize(v3(0, 1, 0))});
        s.renderer.setSky({.zenith = v3(0, 0, 1), .horizon = v3(1, 1, 1), .ground = v3(0, 0, 0)});
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        // The light direction, the eye and the fog color: the light is the first of the three.
        REQUIRE(g.vec3s.size() == 3);
        CHECK(g.vec3s[0].first == kLocLightDirection);
        CHECK(g.vec3s[0].second == std::array<float, 3>{0.0F, 1.0F, 0.0F});
        REQUIRE(g.clearColors.size() == 1);
        CHECK(g.clearColors[0] == std::array<float, 4>{1.0F, 1.0F, 1.0F, 1.0F});
        CHECK(g.vec3s[2].second == std::array<float, 3>{1.0F, 1.0F, 1.0F}); // fog = horizon
    }
    SECTION("two hundred submits of one mesh is one VAO bind") {
        s.renderer.beginFrame(800, 600, s.camera);
        for (int i = 0; i < 200; ++i) {
            s.renderer.submitMesh(s.a, math::translate(v3(static_cast<float>(i), 0, 0)));
        }
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.submitted == 200);
        CHECK(stats.drawCalls == 200);
        CHECK(stats.vaoBinds == 1);
        CHECK(uploadsAt(kLocModel).size() == 200);
    }
}

// ------------------------------------------------------------------ M2.6: wireframe overlay
TEST_CASE("submitWireframe draws after the solids as lines with culling off, then restores",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    s.renderer.beginFrame(1280, 720, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, math::translate(v3(1, 0, 0)));
    s.renderer.submitWireframe(s.b, math::translate(v3(2, 0, 0)));
    const FrameStats stats = s.renderer.endFrame();

    CHECK(stats.submitted == 1);
    CHECK(stats.wireframes == 2);
    CHECK(stats.drawCalls == 3);
    REQUIRE(g.draws.size() == 3);
    CHECK(g.draws[0].vao == s.a.vao()); // solids first
    CHECK(g.draws[1].vao == s.b.vao());
    CHECK(g.draws[2].vao == s.b.vao());

    // LINE mode and no culling only around the wireframe draws, both restored afterwards.
    const auto solidDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
    const auto line = std::ranges::find(g.trace, "PolygonMode LINE");
    const auto cullOff = std::ranges::find(g.trace, "Disable " + std::to_string(GL_CULL_FACE));
    const auto wireDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
    const auto fill = std::ranges::find(g.trace, "PolygonMode FILL");
    REQUIRE(line != g.trace.end());
    REQUIRE(fill != g.trace.end());
    REQUIRE(cullOff != g.trace.end());
    CHECK(solidDraw < line);
    CHECK(line < wireDraw);
    CHECK(cullOff < wireDraw);
    CHECK(wireDraw < fill);
    CHECK(g.enabled.contains(GL_CULL_FACE)); // re-enabled for the next frame
    // The overlay is an x-ray: colliders inside solid geometry (the player's skinned box) must
    // still show, so depth testing is off for the lines and back on afterwards.
    // The frame's first Disable(GL_DEPTH_TEST) is the sky's, before the solids: this is the
    // next one, after the solid draw.
    const auto depthOff =
        std::find(solidDraw, g.trace.end(), "Disable " + std::to_string(GL_DEPTH_TEST));
    REQUIRE(depthOff != g.trace.end());
    CHECK(depthOff < wireDraw);
    CHECK(g.enabled.contains(GL_DEPTH_TEST));
    CHECK(g.boundVao == 0); // no VAO left bound for the next frame

    SECTION("the wireframe list is per frame too") {
        s.renderer.beginFrame(1280, 720, s.camera);
        const FrameStats next = s.renderer.endFrame();
        CHECK(next.wireframes == 0);
        CHECK(next.drawCalls == 0);
    }
    SECTION("uModelMatrix is uploaded for wireframes as for solids") {
        CHECK(uploadsAt(kLocModel).size() == 3);
    }
}

// ------------------------------------------------------------------ M2.8: HUD pass
TEST_CASE("submitHud draws last, in canvas space, with depth testing off",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    s.renderer.beginFrame(1600, 900, s.camera);
    CHECK_THAT(s.renderer.hudWidth(), Catch::Matchers::WithinAbs(100.0 * 16.0 / 9.0, 1e-3));
    s.renderer.submitHud(s.b, math::translate(v3(150, 90, 0)));
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.a, Mat4::identity());
    s.renderer.submitHud(s.b, math::translate(v3(160, 90, 0)));
    const FrameStats stats = s.renderer.endFrame();

    CHECK(stats.submitted == 1);
    CHECK(stats.wireframes == 1);
    CHECK(stats.hudElements == 2);
    CHECK(stats.drawCalls == 4);
    REQUIRE(g.draws.size() == 4);
    CHECK(g.draws[0].vao == s.a.vao()); // solid
    CHECK(g.draws[1].vao == s.a.vao()); // wireframe
    CHECK(g.draws[2].vao == s.b.vao()); // HUD, last
    CHECK(g.draws[3].vao == s.b.vao());

    SECTION("the HUD items see an orthographic view-projection over the 100-unit canvas") {
        const std::vector<Mat4> vps = uploadsAt(kLocViewProjection);
        REQUIRE(vps.size() == 2); // the camera once, the canvas once
        const Mat4 expected = math::orthographic(0.0F, s.renderer.hudWidth(), 0.0F,
                                                 Renderer::kHudHeight, -1.0F, 1.0F);
        CHECK(approxEq(expected, vps[1].m));
        // ...and it is uploaded after the wireframe draw and before the first HUD draw.
        const auto wireDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
        const auto hudDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        auto secondVp =
            std::ranges::find(g.trace, "UniformMatrix4fv " + std::to_string(kLocViewProjection));
        secondVp = std::find(secondVp + 1, g.trace.end(),
                             "UniformMatrix4fv " + std::to_string(kLocViewProjection));
        REQUIRE(secondVp != g.trace.end());
        CHECK(wireDraw < secondVp);
        CHECK(secondVp < hudDraw);
    }
    SECTION("depth testing is off for the HUD and back on afterwards") {
        const auto hudDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        // The last Disable(GL_DEPTH_TEST) before the HUD draw is not followed by an Enable before
        // it.
        const std::string off = "Disable " + std::to_string(GL_DEPTH_TEST);
        const std::string on = "Enable " + std::to_string(GL_DEPTH_TEST);
        bool depthOn = true;
        for (auto it = g.trace.begin(); it != hudDraw; ++it) {
            if (*it == off) {
                depthOn = false;
            }
            if (*it == on) {
                depthOn = true;
            }
        }
        CHECK_FALSE(depthOn);
        CHECK(g.enabled.contains(GL_DEPTH_TEST)); // restored by the end of the frame
        CHECK(g.enabled.contains(GL_CULL_FACE));
        CHECK(g.boundVao == 0);
    }
    SECTION("the HUD list is per frame") {
        s.renderer.beginFrame(1600, 900, s.camera);
        const FrameStats next = s.renderer.endFrame();
        CHECK(next.hudElements == 0);
        CHECK(next.drawCalls == 0);
    }
    SECTION("a zero-height framebuffer gives a square canvas, not a NaN") {
        s.renderer.beginFrame(0, 0, s.camera);
        CHECK_THAT(s.renderer.hudWidth(), Catch::Matchers::WithinAbs(100.0, 1e-3));
    }
}

// ------------------------------------------------------------------ M4.17a: interface quads
namespace {

// The uploads of one interface uniform, in call order.
std::vector<UiUpload> uiUploadsAt(GLint location) {
    std::vector<UiUpload> out;
    for (const UiUpload& upload : g.uiUploads) {
        if (upload.location == location) {
            out.push_back(upload);
        }
    }
    return out;
}

std::array<float, 4> asArray(math::Vec4 v) {
    return {v.x, v.y, v.z, v.w};
}

// The mockups' panel: solid on the left, fading out to the right, no outline.
UiQuad panelQuad() {
    return {
        .origin = math::Vec2(0.0F, 0.0F),
        .size = math::Vec2(58.0F, 100.0F),
        .fill = math::Vec4(0.065F, 0.105F, 0.13F, 0.97F),
        .fillRight = math::Vec4(0.065F, 0.105F, 0.13F, 0.0F),
        .border = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
        .borderWidth = 0.0F,
        .radius = 0.0F,
        .cut = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
        .cell = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F), // no source and no weight: the defaults
    };
}

// An outlined button with one cut corner, read from the font atlas: every field differs from
// the panel's. No real quad is both; this one is here to tell the uniforms apart.
UiQuad buttonQuad() {
    return {
        .origin = math::Vec2(10.5F, 25.9F),
        .size = math::Vec2(44.4F, 7.3F),
        .fill = math::Vec4(0.31F, 0.88F, 0.84F, 1.0F),
        .fillRight = math::Vec4(0.11F, 0.17F, 0.2F, 1.0F),
        .border = math::Vec4(0.34F, 0.44F, 0.47F, 1.0F),
        .borderWidth = 0.15F,
        .radius = 0.4F,
        .cut = math::Vec4(0.25F, 0.5F, 1.3F, 0.75F),
        .source = engine::UiSource::Glyph,
        .cell = math::Vec4(0.8125F, 0.75F, 0.0625F, 0.125F),
        .weight = 1.25F,
    };
}

} // namespace

TEST_CASE("submitUi draws the interface's rectangles between the wireframes and the HUD glyphs",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const UiQuad panel = panelQuad();
    const UiQuad button = buttonQuad();

    // Submitted between the other lists on purpose: the pass order is the renderer's.
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitHud(s.b, math::translate(v3(150, 90, 0)));
    s.renderer.submitUi(panel);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    s.renderer.submitUi(button);
    const FrameStats stats = s.renderer.endFrame();

    // The lit mesh, the wireframe, the two quads, the glyph.
    REQUIRE(g.draws.size() == 5);
    const DrawCall& lit = g.draws[0];
    const DrawCall& wire = g.draws[1];
    const DrawCall& first = g.draws[2];
    const DrawCall& second = g.draws[3];
    const DrawCall& glyph = g.draws[4];
    REQUIRE(g.skyDraws.size() == 1);
    REQUIRE(g.postDraws.size() == 1);

    SECTION("stats: each submit is counted, and each quad is one more draw call") {
        CHECK(stats.uiQuads == 2);
        CHECK(stats.drawCalls == 5);
        CHECK(stats.submitted == 1);
        CHECK(stats.wireframes == 1);
        CHECK(stats.hudElements == 1);
        CHECK(stats.blendedDraws == 0); // that counter is the glass pass's
        CHECK(s.renderer.lastFrameStats().uiQuads == 2);
    }
    SECTION("every quad is the renderer's own unit quad: six indices from offset 0") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.mode == GL_TRIANGLES);
            CHECK(quad.type == GL_UNSIGNED_INT);
            CHECK(quad.count == 6);
            CHECK(quad.offset == 0);
            CHECK(quad.vao != 0);
            CHECK(quad.vao != s.a.vao());
            CHECK(quad.vao != s.b.vao());
            CHECK(quad.vao != g.skyDraws.front().vao); // not the full-screen triangle either
        }
        CHECK(first.vao == second.vao); // one mesh for all of them
        // Bound once for the whole pass, then unbound: the rectangle travels in uRect.
        CHECK(std::ranges::count(g.vaoBinds, first.vao) == 1);
    }
    SECTION("onto the window, with a program of its own") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.framebuffer == 0); // past the post pass: no vignette, no outline on it
            CHECK(g.livePrograms.contains(quad.program));
            CHECK(quad.program == g.uiProgram);
            CHECK(quad.program != lit.program);
            CHECK(quad.program != g.skyDraws.front().program);
            CHECK(quad.program != g.postDraws.front().program);
        }
    }
    SECTION("blended with straight alpha, no depth test, back faces still culled") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.blend);
            CHECK_FALSE(quad.depthTest); // painter's order: a later quad covers an earlier one
            CHECK(quad.cullFace);
        }
        CHECK(g.blendSource == GL_SRC_ALPHA);
        CHECK(g.blendDestination == GL_ONE_MINUS_SRC_ALPHA);
    }
    SECTION("the order: the post pass, the wireframes, the quads, the glyphs") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        // By reference: MSVC's checked iterators are not cheap to copy, and clang-tidy says so.
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        // The renderer's triangle is drawn twice: the sky, then the post pass.
        const std::string triangleDraw = "DrawArrays " + std::to_string(g.postDraws.front().vao);
        const auto postDraw = after(at(triangleDraw), triangleDraw);
        const auto fill = at("PolygonMode FILL"); // the wireframes are over
        const auto quadDraw = at("DrawElements " + std::to_string(first.vao));
        // Mesh b is drawn twice too: the wireframe, then the glyph.
        const std::string meshDraw = "DrawElements " + std::to_string(s.b.vao());
        const auto wireDraw = at(meshDraw);
        const auto glyphDraw = after(wireDraw, meshDraw);
        for (const auto& it : {postDraw, fill, quadDraw, wireDraw, glyphDraw}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(postDraw < wireDraw);
        CHECK(wireDraw < fill);
        CHECK(fill < quadDraw); // drawn filled, not as lines
        CHECK(quadDraw < glyphDraw);
        CHECK(wire.vao == s.b.vao());
        CHECK(glyph.vao == s.b.vao());
    }
    SECTION("the glyphs after it draw as before: the objects program, their own VAO, unblended") {
        // The pass changes the program, the VAO and the blend state under the HUD list. A list
        // that trusted the last VAO it saw would draw the glyph with the quad's.
        CHECK(glyph.vao == s.b.vao());
        CHECK(glyph.program == lit.program);
        CHECK_FALSE(glyph.blend);
        CHECK_FALSE(glyph.depthTest);
        CHECK(glyph.cullFace);
        CHECK(glyph.count == s.b.indexCount());
        // And the frame ends as it did: nothing bound, no blending, depth test and writes on.
        CHECK(g.boundVao == 0);
        CHECK_FALSE(g.enabled.contains(GL_BLEND));
        CHECK(g.enabled.contains(GL_DEPTH_TEST));
        CHECK(g.enabled.contains(GL_CULL_FACE));
        CHECK(g.depthMask);
        CHECK(g.currentProgram == lit.program);
    }
    SECTION("the wireframe before it is not blended and not drawn with the interface program") {
        CHECK_FALSE(wire.blend);
        CHECK(wire.program == lit.program);
    }
    SECTION("each quad's ten uniforms go up in submit order, before its draw") {
        // `draws` is how many DrawElements came before the upload: 2 for the first quad (the
        // lit mesh and the wireframe), 3 for the second.
        const auto check = [](GLint location, std::array<float, 4> one, std::array<float, 4> two) {
            const std::vector<UiUpload> uploads = uiUploadsAt(location);
            INFO("uniform location " << location);
            REQUIRE(uploads.size() == 2);
            CHECK(uploads[0].value == one);
            CHECK(uploads[1].value == two);
            CHECK(uploads[0].draws == 2);
            CHECK(uploads[1].draws == 3);
            CHECK(uploads[0].program == g.uiProgram);
            CHECK(uploads[1].program == g.uiProgram);
        };
        // uRect packs the corner and the size: xy the origin, zw the width and the height.
        check(kLocUiRect, {0.0F, 0.0F, 58.0F, 100.0F}, {10.5F, 25.9F, 44.4F, 7.3F});
        check(kLocUiFillLeft, asArray(panel.fill), asArray(button.fill));
        check(kLocUiFillRight, asArray(panel.fillRight), asArray(button.fillRight));
        check(kLocUiBorder, asArray(panel.border), asArray(button.border));
        // Top left, top right, bottom right, bottom left, as UiQuad::cut lists them.
        check(kLocUiCut, asArray(panel.cut), {0.25F, 0.5F, 1.3F, 0.75F});
        check(kLocUiBorderWidth, {0.0F, 0.0F, 0.0F, 0.0F}, {0.15F, 0.0F, 0.0F, 0.0F});
        check(kLocUiRadius, {0.0F, 0.0F, 0.0F, 0.0F}, {0.4F, 0.0F, 0.0F, 0.0F});
        // M4.17b. The source as ui.frag's int: 0 the rectangle's own edge, 1 the font atlas'. A
        // quad that names no source is a shape, with no cell and no weight.
        check(kLocUiSource, {0.0F, 0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F});
        check(kLocUiCell, {0.0F, 0.0F, 0.0F, 0.0F}, {0.8125F, 0.75F, 0.0625F, 0.125F});
        check(kLocUiWeight, {0.0F, 0.0F, 0.0F, 0.0F}, {1.25F, 0.0F, 0.0F, 0.0F});
        CHECK(panel.source == engine::UiSource::Shape);
        CHECK(static_cast<int>(engine::UiSource::Shape) == 0);
        CHECK(static_cast<int>(engine::UiSource::Glyph) == 1);
    }
    SECTION("the font atlas is bound on a unit of its own and named to the shader once") {
        // M4.17b. Units 0 to 3 hold the palette, the mask, the scene and its depth.
        const std::vector<UiUpload> samplers = uiUploadsAt(kLocUiFontMap);
        REQUIRE(samplers.size() == 1);
        CHECK(samplers[0].value[0] == 4.0F);
        CHECK(samplers[0].program == g.uiProgram);
        CHECK(samplers[0].draws <= 2); // before the first quad
        const auto heldOn = [](GLenum unit) {
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [unit](const auto& b) { return b.first == unit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        const GLuint atlas = heldOn(GL_TEXTURE4);
        CHECK(g.liveTextures.contains(atlas));
        for (const GLenum unit :
             {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}, GLenum{GL_TEXTURE2}, GLenum{GL_TEXTURE3}}) {
            CHECK(heldOn(unit) != atlas);
        }
        // Bound once a frame, not once a quad.
        CHECK(std::ranges::count(g.textureBinds, std::pair<GLenum, GLuint>{GL_TEXTURE4, atlas}) ==
              1);

        // A distance field is read between its texels: that is what makes one atlas sharp at
        // every size. The palette and the mask are grids of flat swatches and must not blend.
        CHECK(g.minFilters.at(atlas) == GL_LINEAR);
        CHECK(g.magFilters.at(atlas) == GL_LINEAR);
        for (const GLenum unit : {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}}) {
            CHECK(g.minFilters.at(heldOn(unit)) == GL_NEAREST);
            CHECK(g.magFilters.at(heldOn(unit)) == GL_NEAREST);
        }
    }
    SECTION("the atlas' spread goes up once a frame: what turns a texel's value into texels") {
        const std::vector<UiUpload> spreads = uiUploadsAt(kLocUiSpread);
        REQUIRE(spreads.size() == 1);
        CHECK(spreads[0].value[0] == Renderer::kUiAtlasSpread);
        CHECK(spreads[0].program == g.uiProgram);
        CHECK(spreads[0].draws <= 2);
    }
    SECTION("the canvas projection and the size of a pixel go up once a frame, before the quads") {
        const std::vector<Mat4> projections = uploadsAt(kLocUiProjection);
        REQUIRE(projections.size() == 1);
        // The HUD's canvas: kHudHeight units high, as wide as the aspect makes it, origin
        // bottom-left. A quad and a glyph at the same coordinates land on the same pixels.
        CHECK(approxEq(math::orthographic(0.0F, s.renderer.hudWidth(), 0.0F, Renderer::kHudHeight,
                                          -1.0F, 1.0F),
                       projections[0].m));
        const auto projectionAt =
            std::ranges::find(g.trace, "UniformMatrix4fv " + std::to_string(kLocUiProjection));
        const auto quadDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(first.vao));
        CHECK(projectionAt < quadDraw);
        // The glyphs keep their own upload of the same matrix, under the objects program's name.
        CHECK(uploadsAt(kLocViewProjection).size() == 2);

        // uPixel: canvas units per framebuffer pixel, what the shader's edge ramp is one of.
        const std::vector<UiUpload> pixels = uiUploadsAt(kLocUiPixel);
        REQUIRE(pixels.size() == 1);
        CHECK_THAT(pixels[0].value[0], Catch::Matchers::WithinRel(100.0F / 900.0F, 1e-6F));
        CHECK(pixels[0].draws <= 2);
        CHECK(pixels[0].program == g.uiProgram);
    }
    SECTION("the list is per frame") {
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        const FrameStats next = s.renderer.endFrame();
        CHECK(next.uiQuads == 0);
        CHECK(next.drawCalls == 0);
        CHECK(g.draws.empty());
        CHECK(uiUploadsAt(kLocUiRect).empty());
    }
}

TEST_CASE("submitUi keeps the quad it is given and the order it is given in",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    SECTION("the quad is copied at the call: a later change does not reach the frame") {
        UiQuad quad = buttonQuad();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(quad);
        quad.origin = math::Vec2(90.0F, 90.0F);
        quad.fill = math::Vec4(1.0F, 0.0F, 0.0F, 1.0F);
        quad.radius = 3.0F;
        (void)s.renderer.endFrame();

        const UiQuad original = buttonQuad();
        REQUIRE(uiUploadsAt(kLocUiRect).size() == 1);
        CHECK(uiUploadsAt(kLocUiRect)[0].value == std::array<float, 4>{10.5F, 25.9F, 44.4F, 7.3F});
        CHECK(uiUploadsAt(kLocUiFillLeft)[0].value == asArray(original.fill));
        CHECK(uiUploadsAt(kLocUiRadius)[0].value[0] == original.radius);
    }
    SECTION("painter's order: quads are drawn as submitted, never sorted") {
        // Five quads told apart by their x, submitted right to left and out of size order.
        const std::array<float, 5> xs{80.0F, 10.0F, 120.0F, 40.0F, 0.0F};
        s.renderer.beginFrame(1280, 720, s.camera);
        for (const float x : xs) {
            UiQuad quad = panelQuad();
            quad.origin = math::Vec2(x, 50.0F);
            quad.size = math::Vec2(200.0F - x, 5.0F);
            s.renderer.submitUi(quad);
        }
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.uiQuads == 5);
        const std::vector<UiUpload> rects = uiUploadsAt(kLocUiRect);
        REQUIRE(rects.size() == xs.size());
        for (std::size_t i = 0; i < xs.size(); ++i) {
            INFO("quad " << i);
            CHECK(rects[i].value[0] == xs[i]);
            CHECK(rects[i].draws == i); // its own draw is the next one
        }
    }
    SECTION("a frame with no quads draws none and counts none") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitHud(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.uiQuads == 0);
        CHECK(stats.drawCalls == 1);
        REQUIRE(g.draws.size() == 1);
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK_FALSE(g.draws[0].blend);
        CHECK(uiUploadsAt(kLocUiRect).empty());
    }
    SECTION("uPixel follows the framebuffer's height alone") {
        // 100 canvas units is the height whatever the window: a pixel is 100 / height of them.
        // The width changes the canvas' width, not the size of a pixel.
        const auto pixelAt = [&s](int width, int height) {
            clearRecording();
            s.renderer.beginFrame(width, height, s.camera);
            s.renderer.submitUi(panelQuad());
            (void)s.renderer.endFrame();
            const std::vector<UiUpload> pixels = uiUploadsAt(kLocUiPixel);
            REQUIRE(pixels.size() == 1);
            return pixels[0].value[0];
        };
        CHECK_THAT(pixelAt(1280, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
        CHECK_THAT(pixelAt(3840, 2160), Catch::Matchers::WithinRel(100.0F / 2160.0F, 1e-6F));
        CHECK_THAT(pixelAt(960, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
        CHECK_THAT(pixelAt(2560, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
    }
    SECTION("a minimised window draws no quad and divides by no height") {
        // 0 x 0: there is no target, so the frame is skipped whole, uPixel's division included.
        s.renderer.beginFrame(0, 0, s.camera);
        s.renderer.submitUi(panelQuad());
        (void)s.renderer.endFrame();
        CHECK(g.draws.empty());
        CHECK(g.uiUploads.empty());
        CHECK(uploadsAt(kLocUiProjection).empty());
    }
    SECTION("the quads of a frame do not leak into the next") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(panelQuad());
        s.renderer.submitUi(buttonQuad());
        (void)s.renderer.endFrame();
        clearRecording();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(buttonQuad());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.uiQuads == 1);
        CHECK(g.draws.size() == 1);
        CHECK(uiUploadsAt(kLocUiRect).size() == 1);
    }
}

// ------------------------------------------------------------------ M3.7b: brightness zones
namespace {

std::vector<int> intsAt(GLint location) {
    std::vector<int> out;
    for (const auto& [loc, v] : g.ints) {
        if (loc == location) {
            out.push_back(v);
        }
    }
    return out;
}

// Every vec3 array uploaded to `location` this frame, in call order.
std::vector<std::vector<std::array<float, 3>>> vec3UploadsAt(GLint location) {
    std::vector<std::vector<std::array<float, 3>>> out;
    for (const auto& [loc, values] : g.vec3Arrays) {
        if (loc == location) {
            out.push_back(values);
        }
    }
    return out;
}

// The first vec3 array uploaded to `location`; empty when there was none.
std::vector<std::array<float, 3>> vec3UploadAt(GLint location) {
    const auto uploads = vec3UploadsAt(location);
    return uploads.empty() ? std::vector<std::array<float, 3>>{} : uploads.front();
}

// The first vec4 array uploaded to `location`; empty when there was none.
std::vector<std::array<float, 4>> vec4UploadAt(GLint location) {
    for (const auto& [loc, values] : g.vec4Arrays) {
        if (loc == location) {
            return values;
        }
    }
    return {};
}

} // namespace

TEST_CASE("setBrightnessZones feeds the vertex shader's zone array for the solids only",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kMaxBrightnessZones == 16);
    STATIC_CHECK(Renderer::kBrightnessBlend == 4.0F);

    SECTION("no zones: an empty array and a count of 0 for every pass") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(vec3UploadAt(kLocBrightnessZones).empty());
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{0, 0});
    }
    SECTION("zones are packed (zStart, zEnd, value), counted before the solids, zeroed after") {
        const std::array<BrightnessZone, 2> zones{{
            {.zStart = -12.0F, .zEnd = 0.0F, .value = 1.0F},
            {.zStart = -24.0F, .zEnd = -12.0F, .value = 0.25F},
        }};
        s.renderer.setBrightnessZones(zones);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.b, Mat4::identity());
        s.renderer.submitHud(s.b, Mat4::identity());
        (void)s.renderer.endFrame();

        CHECK(vec3UploadAt(kLocBrightnessZones) ==
              std::vector<std::array<float, 3>>{{-12.0F, 0.0F, 1.0F}, {-24.0F, -12.0F, 0.25F}});
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{2, 0});

        // The 2 goes up after use() and before the solid draw; the 0 between the solid draw and
        // the wireframe draw, so the overlay and the HUD see no zones.
        const std::string countUpload = "Uniform1i " + std::to_string(kLocBrightnessZoneCount);
        const auto first = std::ranges::find(g.trace, countUpload);
        REQUIRE(first != g.trace.end());
        const auto second = std::find(first + 1, g.trace.end(), countUpload);
        REQUIRE(second != g.trace.end());
        const auto useAt = std::ranges::find(g.trace, "UseProgram");
        const auto solidDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
        const auto wireDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        CHECK(useAt < first);
        CHECK(first < solidDraw);
        CHECK(solidDraw < second);
        CHECK(second < wireDraw);
    }
    SECTION("the zones persist until set again") {
        const std::array<BrightnessZone, 1> zones{
            {{.zStart = -12.0F, .zEnd = 0.0F, .value = 0.55F}}};
        s.renderer.setBrightnessZones(zones);
        for (int frame = 0; frame < 2; ++frame) {
            s.renderer.beginFrame(800, 600, s.camera);
            (void)s.renderer.endFrame();
        }
        REQUIRE(vec3UploadsAt(kLocBrightnessZones).size() == 2);
        CHECK(vec3UploadsAt(kLocBrightnessZones)[1] ==
              std::vector<std::array<float, 3>>{{-12.0F, 0.0F, 0.55F}});
        s.renderer.setBrightnessZones({});
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        REQUIRE(vec3UploadsAt(kLocBrightnessZones).size() == 3);
        CHECK(vec3UploadsAt(kLocBrightnessZones)[2].empty());
    }
    SECTION("more than kMaxBrightnessZones: the first sixteen are kept") {
        std::array<BrightnessZone, Renderer::kMaxBrightnessZones + 1> zones{};
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const float zEnd = -12.0F * static_cast<float>(i);
            zones[i] = {.zStart = zEnd - 12.0F, .zEnd = zEnd, .value = 1.0F};
        }
        s.renderer.setBrightnessZones(zones);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const auto uploaded = vec3UploadAt(kLocBrightnessZones);
        REQUIRE(uploaded.size() == Renderer::kMaxBrightnessZones);
        CHECK(uploaded.front() == std::array<float, 3>{-12.0F, 0.0F, 1.0F});
        CHECK(uploaded.back() == std::array<float, 3>{-192.0F, -180.0F, 1.0F});
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{16, 0});
    }
}

// ------------------------------------------------------------------ M3.7c: point lights
namespace {} // namespace

TEST_CASE("setPointLights feeds the fragment shader's light arrays for the solids only",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kMaxPointLights == 64);

    SECTION("no lights: empty arrays and a count of 0 for every pass") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(g.vec4Arrays.size() == 1);
        CHECK(vec4UploadAt(kLocPointLightPositions).empty());
        CHECK(vec3UploadAt(kLocPointLightColors).empty());
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{0, 0});
    }
    SECTION("positions carry the radius in w, colors go separately, count zeroed after solids") {
        const std::array<PointLight, 2> lights{{
            {.position = v3(1, 3, -5), .color = v3(0.6F, 0.5F, 0.4F), .radius = 5.0F},
            {.position = v3(-2, 2.5F, -9), .color = v3(0.1F, 0.2F, 0.3F), .radius = 1.5F},
        }};
        s.renderer.setPointLights(lights);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.b, Mat4::identity());
        s.renderer.submitHud(s.b, Mat4::identity());
        (void)s.renderer.endFrame();

        CHECK(vec4UploadAt(kLocPointLightPositions) ==
              std::vector<std::array<float, 4>>{{1.0F, 3.0F, -5.0F, 5.0F},
                                                {-2.0F, 2.5F, -9.0F, 1.5F}});
        CHECK(vec3UploadAt(kLocPointLightColors) ==
              std::vector<std::array<float, 3>>{{0.6F, 0.5F, 0.4F}, {0.1F, 0.2F, 0.3F}});
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{2, 0});

        const std::string countUpload = "Uniform1i " + std::to_string(kLocPointLightCount);
        const auto first = std::ranges::find(g.trace, countUpload);
        REQUIRE(first != g.trace.end());
        const auto second = std::find(first + 1, g.trace.end(), countUpload);
        REQUIRE(second != g.trace.end());
        const auto solidDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
        const auto wireDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        CHECK(std::ranges::find(g.trace, "UseProgram") < first);
        CHECK(first < solidDraw);
        CHECK(solidDraw < second);
        CHECK(second < wireDraw);
    }
    SECTION("more than kMaxPointLights: the first sixty-four are kept") {
        std::array<PointLight, Renderer::kMaxPointLights + 1> lights{};
        for (std::size_t i = 0; i < lights.size(); ++i) {
            lights[i] = {
                .position = v3(0, 3, -static_cast<float>(i)), .color = v3(1, 1, 1), .radius = 5.0F};
        }
        s.renderer.setPointLights(lights);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const auto positions = vec4UploadAt(kLocPointLightPositions);
        REQUIRE(positions.size() == Renderer::kMaxPointLights);
        CHECK(positions.front() == std::array<float, 4>{0.0F, 3.0F, 0.0F, 5.0F});
        CHECK(positions.back() == std::array<float, 4>{0.0F, 3.0F, -63.0F, 5.0F});
        CHECK(vec3UploadAt(kLocPointLightColors).size() == Renderer::kMaxPointLights);
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{64, 0});
    }
}

// ------------------------------------------------------------------ M4.11: the sky pass
TEST_CASE("endFrame opens with the sky: one triangle, its own program, depth test off",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const engine::Sky sky{
        .zenith = v3(0.2F, 0.45F, 0.85F),
        .horizon = v3(0.7F, 0.85F, 0.95F),
        .ground = v3(0.45F, 0.48F, 0.5F),
    };
    s.camera.position = v3(0.0F, 2.5F, 4.5F);
    s.camera.target = v3(0.0F, 1.1F, -8.0F);
    s.renderer.setSky(sky);
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    s.renderer.submitHud(s.b, Mat4::identity());
    const FrameStats stats = s.renderer.endFrame();

    SECTION("one DrawArrays of three vertices, on a mesh of the renderer's own") {
        REQUIRE(g.skyDraws.size() == 1);
        const SkyDraw& draw = g.skyDraws.front();
        CHECK(draw.mode == GL_TRIANGLES);
        CHECK(draw.first == 0);
        CHECK(draw.count == 3);
        CHECK(draw.vao != 0);
        CHECK(draw.vao != s.a.vao());
        CHECK(draw.vao != s.b.vao());
        CHECK_FALSE(draw.depthTest); // behind everything by being first, not by its depth
        CHECK(g.enabled.contains(GL_CULL_FACE));
        // The sky is not one of the three lists: the counters are what was submitted. The
        // wireframe and the HUD item share mesh b, and it is bound twice: the interface pass
        // (M4.17a) sits between them with a quad of its own.
        CHECK(stats.drawCalls == 3);
        CHECK(stats.vaoBinds == 3);
        CHECK(g.draws.size() == 3);
    }
    SECTION("the order: depth off, sky program, its uniforms, the draw, depth on, the scene") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        // By reference: MSVC's checked iterators are not cheap to copy, and clang-tidy says so.
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        const auto depthOff = at("Disable " + std::to_string(GL_DEPTH_TEST));
        const auto skyUse = at("UseProgram");
        const auto inverse = at("UniformMatrix4fv " + std::to_string(kLocInverseViewProjection));
        const auto horizon = at("Uniform3f " + std::to_string(kLocSkyHorizon));
        const auto skyDraw = at("DrawArrays " + std::to_string(g.skyDraws.front().vao));
        const auto depthOn = after(skyDraw, "Enable " + std::to_string(GL_DEPTH_TEST));
        const auto objectsUse = after(skyUse, "UseProgram");
        const auto firstListDraw = at("DrawElements " + std::to_string(s.a.vao()));
        for (const auto& it :
             {depthOff, skyUse, inverse, horizon, skyDraw, depthOn, objectsUse, firstListDraw}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(depthOff < skyDraw);
        CHECK(skyUse < inverse);
        CHECK(skyUse < horizon);
        CHECK(inverse < skyDraw);
        CHECK(horizon < skyDraw);
        CHECK(skyDraw < depthOn);
        CHECK(depthOn < firstListDraw); // the solids are depth-tested again
        CHECK(skyDraw < objectsUse);
        CHECK(objectsUse < firstListDraw);
        // Four programs, each current for its own pass.
        REQUIRE(g.livePrograms.size() == 4);
        CHECK(g.livePrograms.contains(g.skyDraws.front().program));
        CHECK(g.currentProgram != g.skyDraws.front().program); // the objects program drew last
    }
    SECTION("the three colors are the sky's, each uploaded once") {
        REQUIRE(g.skyColors.size() == 3);
        const auto colorAt = [](GLint location) {
            const auto it = std::ranges::find_if(
                g.skyColors, [location](const auto& v) { return v.first == location; });
            REQUIRE(it != g.skyColors.end());
            return it->second;
        };
        CHECK(colorAt(kLocSkyZenith) == std::array<float, 3>{0.2F, 0.45F, 0.85F});
        CHECK(colorAt(kLocSkyHorizon) == std::array<float, 3>{0.7F, 0.85F, 0.95F});
        CHECK(colorAt(kLocSkyGround) == std::array<float, 3>{0.45F, 0.48F, 0.5F});
    }
    SECTION("uInverseViewProjection undoes the frame's view-projection") {
        const std::vector<Mat4> inverses = uploadsAt(kLocInverseViewProjection);
        REQUIRE(inverses.size() == 1);
        const Mat4 viewProjection = s.camera.viewProjection(1600.0F / 900.0F);
        CHECK(approxEq(Mat4::identity(), (viewProjection * inverses[0]).m, 1e-3F));
        // The same matrix the objects program got: sky and scene share one camera.
        CHECK(approxEq(viewProjection, uploadsAt(kLocViewProjection)[0].m));

        // What sky.vert does with it: a screen corner on the far plane minus the same corner on
        // the near plane is the view direction through it. Through the centre that is the
        // camera's own forward.
        const auto unproject = [&](float x, float y, float z) {
            const math::Vec4 world = inverses[0] * math::Vec4(x, y, z, 1.0F);
            return v3(world.x / world.w, world.y / world.w, world.z / world.w);
        };
        const Vec3 ray =
            math::normalize(unproject(0.0F, 0.0F, 1.0F) - unproject(0.0F, 0.0F, -1.0F));
        const Vec3 forward = math::normalize(s.camera.target - s.camera.position);
        CHECK(std::fabs(ray.x - forward.x) < 1e-3F);
        CHECK(std::fabs(ray.y - forward.y) < 1e-3F);
        CHECK(std::fabs(ray.z - forward.z) < 1e-3F);
        // The top of the screen looks higher than the bottom, the right further right.
        const Vec3 top =
            math::normalize(unproject(0.0F, 1.0F, 1.0F) - unproject(0.0F, 1.0F, -1.0F));
        const Vec3 bottom =
            math::normalize(unproject(0.0F, -1.0F, 1.0F) - unproject(0.0F, -1.0F, -1.0F));
        const Vec3 right =
            math::normalize(unproject(1.0F, 0.0F, 1.0F) - unproject(1.0F, 0.0F, -1.0F));
        CHECK(top.y > forward.y);
        CHECK(bottom.y < forward.y);
        CHECK(right.x > forward.x);
    }
    SECTION("the fog and the clear color are the horizon: far geometry melts into the sky") {
        const auto fog =
            std::ranges::find_if(g.vec3s, [](const auto& v) { return v.first == kLocFogColor; });
        REQUIRE(fog != g.vec3s.end());
        CHECK(fog->second == std::array<float, 3>{0.7F, 0.85F, 0.95F});
        s.renderer.beginFrame(1600, 900, s.camera);
        REQUIRE_FALSE(g.clearColors.empty());
        CHECK(g.clearColors.back() == std::array<float, 4>{0.7F, 0.85F, 0.95F, 1.0F});
    }
    SECTION("setSky is read every frame, and the sky is drawn on an empty frame too") {
        s.renderer.setSky(
            {.zenith = v3(0, 0, 0.1F), .horizon = v3(0.1F, 0, 0), .ground = v3(0, 0, 0)});
        g.skyColors.clear();
        s.renderer.beginFrame(1600, 900, s.camera);
        const FrameStats empty = s.renderer.endFrame();
        CHECK(empty.drawCalls == 0);
        CHECK(g.skyDraws.size() == 2);
        REQUIRE(g.skyColors.size() == 3);
        const auto horizon = std::ranges::find_if(
            g.skyColors, [](const auto& v) { return v.first == kLocSkyHorizon; });
        REQUIRE(horizon != g.skyColors.end());
        CHECK(horizon->second == std::array<float, 3>{0.1F, 0.0F, 0.0F});
    }
    SECTION("a minimised window draws no sky: no inverse of a degenerate projection goes up") {
        g.mat4s.clear();
        g.skyDraws.clear();
        s.renderer.beginFrame(0, 0, s.camera);
        (void)s.renderer.endFrame();
        CHECK(uploadsAt(kLocInverseViewProjection).empty());
        CHECK(g.skyDraws.empty());
    }
}

// ------------------------------------------------------------------ M4.12: the glass pass
TEST_CASE("endFrame draws each mesh's blended tail after every opaque part, blending on",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    // Created after s.a and s.b, so its VAO sorts last: two opaque triangles, one of glass.
    const Mesh wall(glazed(2, 1));
    const Mesh pane(glazed(0, 2)); // nothing but glass
    clearRecording();
    const std::size_t indexSize = sizeof(std::uint32_t);

    SECTION("a mesh with a tail is drawn twice: its front, then the tail from its byte offset") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(wall, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.submitted == 2);
        CHECK(stats.drawCalls == 3);
        CHECK(stats.blendedDraws == 1);
        REQUIRE(g.draws.size() == 3);

        // Opaque pass, sorted by VAO: the plain triangle, then the wall's first six indices.
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK(g.draws[0].count == 3);
        CHECK(g.draws[1].vao == wall.vao());
        CHECK(g.draws[1].count == 6);
        for (std::size_t i = 0; i < 2; ++i) {
            CHECK(g.draws[i].offset == 0);
            CHECK_FALSE(g.draws[i].blend);
            CHECK(g.draws[i].depthMask);
        }

        // Glass pass: the wall's last three indices. The offset is in bytes, not in indices.
        const DrawCall& glass = g.draws[2];
        CHECK(glass.vao == wall.vao());
        CHECK(glass.count == 3);
        CHECK(glass.offset == 6 * indexSize);
        CHECK(glass.mode == GL_TRIANGLES);
        CHECK(glass.type == GL_UNSIGNED_INT);
        CHECK(glass.blend);
        CHECK_FALSE(glass.depthMask); // tested against the scene, never written: panes do not
        CHECK(glass.depthTest);       // hide each other, a pillar in front still hides them
        CHECK(glass.cullFace);        // one face of the thin box, not two layers
        CHECK(g.blendSource == GL_SRC_ALPHA);
        CHECK(g.blendDestination == GL_ONE_MINUS_SRC_ALPHA);
    }

    SECTION("every opaque part comes before any tail, whatever the VAO order") {
        const Mesh late(triangle(1)); // opaque, and its VAO sorts after both glazed meshes
        clearRecording();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(late, Mat4::identity());
        s.renderer.submitMesh(pane, Mat4::identity());
        s.renderer.submitMesh(wall, Mat4::identity());
        s.renderer.submitMesh(wall, math::translate(v3(0, 0, -5)));
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 6); // wall, wall, late; then wall, wall, pane
        CHECK(stats.blendedDraws == 3);
        REQUIRE(g.draws.size() == 6);
        CHECK(std::ranges::is_partitioned(g.draws, [](const DrawCall& d) { return !d.blend; }));
        for (const DrawCall& d : g.draws) {
            CHECK(d.depthMask != d.blend);
        }
    }

    SECTION("a mesh of glass only is skipped by the opaque pass and drawn from offset 0") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(pane, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 1);
        CHECK(stats.blendedDraws == 1);
        REQUIRE(g.draws.size() == 1);
        CHECK(g.draws[0].count == 6);
        CHECK(g.draws[0].offset == 0);
        CHECK(g.draws[0].blend);
    }

    SECTION("a mesh without a tail costs the glass pass nothing: no bind, no uniform, no draw") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(s.b, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(wall, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 4);
        CHECK(stats.blendedDraws == 1);
        // The wall sorts last, so it is still bound when the glass pass reaches it; the two plain
        // meshes it skips on the way are not bound again.
        CHECK(stats.vaoBinds == 3);
        CHECK(listVaoBinds() == std::vector<GLuint>{s.a.vao(), s.b.vao(), wall.vao(), 0});
        // One model and one normal matrix per draw, none for a skipped item.
        CHECK(uploadsAt(kLocModel).size() == 4);
        CHECK(uploadsAt(kLocNormal).size() == 4);
    }

    SECTION("with no glass submitted the frame draws as before") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(s.b, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 2);
        CHECK(stats.blendedDraws == 0);
        REQUIRE(g.draws.size() == 2);
        for (const DrawCall& d : g.draws) {
            CHECK_FALSE(d.blend);
            CHECK(d.depthMask);
            CHECK(d.offset == 0);
        }
    }

    SECTION("wireframes and the HUD draw the whole mesh, tail included, unblended") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitWireframe(wall, Mat4::identity());
        s.renderer.submitHud(wall, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 2);
        CHECK(stats.blendedDraws == 0);
        REQUIRE(g.draws.size() == 2);
        for (const DrawCall& d : g.draws) {
            CHECK(d.count == wall.indexCount());
            CHECK(d.count == 9);
            CHECK(d.offset == 0);
            CHECK_FALSE(d.blend);
            CHECK_FALSE(d.depthTest); // nothing is tested or written: the mask does not matter
        }
    }

    SECTION("the pass leaves no state behind: blending off, depth writes on, for the next clear") {
        for (int frame = 0; frame < 3; ++frame) {
            s.renderer.beginFrame(1280, 720, s.camera);
            s.renderer.submitMesh(wall, Mat4::identity());
            s.renderer.submitWireframe(s.a, Mat4::identity());
            s.renderer.submitHud(s.b, Mat4::identity());
            s.renderer.endFrame();
            CHECK_FALSE(g.enabled.contains(GL_BLEND));
            CHECK(g.depthMask);
        }
        // glClear obeys the depth mask: left off, no frame after the first clears its depth.
        CHECK(g.clears.size() == 3);
        CHECK(g.clearsWithDepthMaskOff == 0);
        // Per frame: the wall's front, its tail, the wireframe, the glyph. Only the tail blends.
        REQUIRE(g.draws.size() == 12);
        for (std::size_t i = 0; i < g.draws.size(); ++i) {
            CHECK(g.draws[i].blend == (i % 4 == 1));
        }
    }
}

// ------------------------------------------------------------------ M4.6: the post pass
TEST_CASE("The scene goes into an off-screen target and reaches the window through the post pass",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    REQUIRE(g.liveFramebuffers.empty()); // made by the first beginFrame, at its size

    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    s.renderer.submitHud(s.b, Mat4::identity());
    const FrameStats stats = s.renderer.endFrame();
    REQUIRE(g.liveFramebuffers.size() == 1);
    const GLuint target = *g.liveFramebuffers.begin();
    REQUIRE(g.draws.size() == 3); // the lit mesh, the wireframe, the glyph
    REQUIRE(g.skyDraws.size() == 1);
    REQUIRE(g.postDraws.size() == 1);

    SECTION("the clear, the sky and the lit list go to the target") {
        REQUIRE(g.clearFramebuffers.size() == 1);
        CHECK(g.clearFramebuffers.front() == target); // or last frame's depth is still in it
        CHECK(g.skyDraws.front().framebuffer == target);
        CHECK(g.draws[0].framebuffer == target);
        CHECK(g.draws[0].vao == s.a.vao());
    }
    SECTION("the post pass is one triangle onto the window, with its own program") {
        const SkyDraw& post = g.postDraws.front();
        CHECK(post.framebuffer == 0);
        CHECK(post.mode == GL_TRIANGLES);
        CHECK(post.first == 0);
        CHECK(post.count == 3);
        // The renderer's own full-screen triangle, bound for the draw: in a core profile a
        // DrawArrays with no VAO draws nothing.
        CHECK(post.vao != 0);
        CHECK(post.vao == g.skyDraws.front().vao);
        // A third program: not the sky's and not the one the meshes are drawn with.
        CHECK(g.livePrograms.contains(post.program));
        CHECK(post.program != g.skyDraws.front().program);
        CHECK(post.program != g.draws[0].program);
        // The window's depth buffer is never cleared any more: the pass must not be tested
        // against it. And the picture replaces what is there, it is not blended over it.
        CHECK_FALSE(post.depthTest);
        CHECK_FALSE(post.blend);
    }
    SECTION("the post shader samples the scene's color texture on a unit of its own") {
        // Units 0 and 1 are the palette and the mask, and the HUD still needs them afterwards.
        const auto sampler = std::ranges::find_if(
            g.ints, [](const auto& upload) { return upload.first == kLocScene; });
        REQUIRE(sampler != g.ints.end());
        CHECK(sampler->second >= 2);
        const GLenum unit = GL_TEXTURE0 + static_cast<GLenum>(sampler->second);
        const auto bind = std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                               [unit](const auto& b) { return b.first == unit; });
        REQUIRE(bind != g.textureBinds.rend());
        CHECK(g.liveTextures.contains(bind->second));
        // Not one of the two the meshes use: what the palette and mask units hold at the end.
        for (const GLenum meshUnit : {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}}) {
            const auto held =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [meshUnit](const auto& b) { return b.first == meshUnit; });
            REQUIRE(held != g.textureBinds.rend());
            CHECK(held->second != bind->second);
        }
        // The palette, the mask, the font atlas, and the target's color and depth.
        CHECK(g.liveTextures.size() == 5);
    }
    SECTION("the post shader reads the scene's depth texture on a fourth unit (M4.6c)") {
        const auto unitOf = [](GLint location) {
            const auto sampler = std::ranges::find_if(
                g.ints, [location](const auto& upload) { return upload.first == location; });
            REQUIRE(sampler != g.ints.end());
            return sampler->second;
        };
        // A sampler left alone reads unit 0, the palette: the outline would be drawn from the
        // palette's red channel.
        const int depthUnit = unitOf(kLocDepth);
        CHECK(depthUnit >= 2);
        CHECK(depthUnit != unitOf(kLocScene));
        const auto heldBy = [](int unit) {
            const GLenum glUnit = GL_TEXTURE0 + static_cast<GLenum>(unit);
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [glUnit](const auto& b) { return b.first == glUnit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        // Each sampler's unit holds the target's own texture of that kind when the frame ends.
        const GLuint depthTexture = heldBy(depthUnit);
        const GLuint sceneTexture = heldBy(unitOf(kLocScene));
        CHECK(g.liveTextures.contains(depthTexture));
        CHECK(depthTexture != sceneTexture);
        REQUIRE(g.textureFormats.contains(depthTexture));
        REQUIRE(g.textureFormats.contains(sceneTexture));
        CHECK(g.textureFormats.at(depthTexture) == GL_DEPTH_COMPONENT24);
        CHECK(g.textureFormats.at(sceneTexture) == GL_RGBA8);
        // The palette and the mask keep their units for the HUD.
        CHECK(g.textureFormats.at(heldBy(0)) != GL_DEPTH_COMPONENT24);
        CHECK(g.textureFormats.at(heldBy(1)) != GL_DEPTH_COMPONENT24);
    }
    SECTION("the overlays are drawn onto the window after it, by the objects program") {
        for (const std::size_t i : {std::size_t{1}, std::size_t{2}}) {
            INFO("draw " << i);
            CHECK(g.draws[i].framebuffer == 0);
            CHECK(g.draws[i].vao == s.b.vao());
            CHECK(g.draws[i].program == g.draws[0].program); // not the post program
            CHECK_FALSE(g.draws[i].depthTest);
            CHECK_FALSE(g.draws[i].blend);
        }
    }
    SECTION("the order: target, clear, sky, lit list, window, post triangle, overlays") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        const std::string triangle = "DrawArrays " + std::to_string(g.skyDraws.front().vao);
        const auto bindTarget = at("BindFramebuffer " + std::to_string(target));
        const auto clear = at("Clear");
        const auto sky = at(triangle);
        const auto lit = at("DrawElements " + std::to_string(s.a.vao()));
        const auto bindWindow = after(lit, "BindFramebuffer 0");
        const auto post = after(sky, triangle);
        const auto overlay = at("DrawElements " + std::to_string(s.b.vao()));
        for (const auto& it : {bindTarget, clear, sky, lit, bindWindow, post, overlay}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(bindTarget < clear);
        CHECK(clear < sky);
        CHECK(sky < lit);
        CHECK(lit < bindWindow);
        CHECK(bindWindow < post);
        CHECK(post < overlay);
    }
    SECTION("the frame ends on the window, with the counters of the three lists only") {
        CHECK(g.boundFramebuffer == 0);
        CHECK(stats.drawCalls == 3); // neither full-screen triangle is one of the lists
        CHECK(stats.submitted == 1);
        CHECK(stats.wireframes == 1);
        CHECK(stats.hudElements == 1);
        CHECK(g.enabled.contains(GL_DEPTH_TEST));
        CHECK(g.depthMask);
        CHECK_FALSE(g.enabled.contains(GL_BLEND));
    }
    SECTION("an overlay that shares the last lit mesh still gets its VAO bound") {
        // drawList skips a bind when the VAO is the one it bound last. The post pass binds the
        // triangle behind its back, so the cache must not survive it.
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitHud(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        REQUIRE(g.draws.size() == 2);
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK(g.draws[1].vao == s.a.vao()); // not the full-screen triangle
        CHECK(g.draws[1].framebuffer == 0);
    }
}

TEST_CASE("The off-screen target follows the framebuffer size", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const auto frame = [&](int width, int height) {
        s.renderer.beginFrame(width, height, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        return s.renderer.endFrame();
    };

    (void)frame(1600, 900);
    REQUIRE(g.liveFramebuffers.size() == 1);
    const GLuint first = *g.liveFramebuffers.begin();
    const std::set<GLuint> firstTextures = g.liveTextures;
    REQUIRE(firstTextures.size() == 5); // three of the renderer's own, two of the target's

    SECTION("frames of one size share one target") {
        for (int i = 0; i < 5; ++i) {
            (void)frame(1600, 900);
        }
        CHECK(g.liveFramebuffers == std::set<GLuint>{first});
        CHECK(g.liveTextures == firstTextures);
    }
    SECTION("a new size makes a new target and releases the old one") {
        // A resize, or the window moving to a display with another pixel density.
        (void)frame(3200, 1800);
        REQUIRE(g.liveFramebuffers.size() == 1);
        CHECK(*g.liveFramebuffers.begin() != first);
        CHECK(g.liveTextures.size() == 5); // two new ones for the two released
        CHECK(g.liveTextures != firstTextures);
        // And the scene of that frame went into the new one.
        CHECK(g.draws.back().framebuffer == *g.liveFramebuffers.begin());
        CHECK(g.clearFramebuffers.back() == *g.liveFramebuffers.begin());
    }
    SECTION("a 0 x 0 frame draws nothing, prints nothing, and the next frame is whole") {
        clearRecording();
        const CaptureStderr err;
        for (int i = 0; i < 3; ++i) {
            const FrameStats minimised = frame(0, 0);
            CHECK(minimised.drawCalls == 0);
            CHECK(minimised.submitted == 1); // counted, never drawn, and gone by the next frame
        }
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.empty());
        CHECK(g.postDraws.empty());
        CHECK(g.liveFramebuffers.empty()); // no target of no size
        CHECK(err.str().empty());          // a minimised window is not an error
        CHECK(g.boundFramebuffer == 0);

        const FrameStats restored = frame(1600, 900);
        CHECK(restored.submitted == 1); // the three skipped submits did not pile up
        CHECK(restored.drawCalls == 1);
        CHECK(g.draws.size() == 1);
        CHECK(g.postDraws.size() == 1);
        CHECK(g.liveFramebuffers.size() == 1);
    }
    SECTION("destroying the renderer releases the target with everything else") {
        {
            Scene other = makeScene();
            other.renderer.beginFrame(800, 600, other.camera);
            (void)other.renderer.endFrame();
            CHECK(g.liveFramebuffers.size() == 2);
        }
        CHECK(g.liveFramebuffers == std::set<GLuint>{first});
    }
}

TEST_CASE("post.frag declares what Renderer uploads, with PostSettings' defaults",
          "[engine][renderer][assets]") {
    // The fake GL resolves any name it knows; the real driver only the uniforms the shader
    // declares. A renamed uniform would upload to location -1 and change nothing, silently.
    const fs::path root = platform::fs::assetRoot();
    std::ifstream in(root / "shaders" / "post.frag");
    const std::string frag((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(frag.empty());
    CHECK(frag.find("uniform sampler2D uScene;") != std::string::npos);
    // Each setting's initialiser is the struct's default, so a renderer that uploads nothing
    // still shows the scene unchanged.
    STATIC_CHECK(engine::PostSettings{}.vignette == 0.0F);
    STATIC_CHECK(engine::PostSettings{}.saturation == 1.0F);
    STATIC_CHECK(engine::PostSettings{}.contrast == 1.0F);
    STATIC_CHECK(engine::PostSettings{}.tint == v3(1.0F, 1.0F, 1.0F));
    CHECK(frag.find("uniform float uVignette = 0.0;") != std::string::npos);
    CHECK(frag.find("uniform float uSaturation = 1.0;") != std::string::npos);
    CHECK(frag.find("uniform float uContrast = 1.0;") != std::string::npos);
    CHECK(frag.find("uniform vec3 uTint = vec3(1.0);") != std::string::npos);
    // The outline (M4.6c): strength 0 by default, so the pass draws no line until asked. The
    // clip planes' initialisers are Camera's defaults.
    CHECK(frag.find("uniform sampler2D uDepth;") != std::string::npos);
    STATIC_CHECK(engine::PostSettings{}.outline == 0.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineStart == 20.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineEnd == 45.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineStart < engine::PostSettings{}.outlineEnd);
    CHECK(frag.find("uniform float uOutlineStrength = 0.0;") != std::string::npos);
    CHECK(frag.find("uniform float uOutlineStart = 20.0;") != std::string::npos);
    CHECK(frag.find("uniform float uOutlineEnd = 45.0;") != std::string::npos);
    STATIC_CHECK(Camera{}.zNear == 0.1F);
    STATIC_CHECK(Camera{}.zFar == 100.0F);
    CHECK(frag.find("uniform float uNear = 0.1;") != std::string::npos);
    CHECK(frag.find("uniform float uFar = 100.0;") != std::string::npos);
    // Whole texels, so the neighbors are exactly one pixel away and nothing is filtered.
    CHECK(frag.find("texelFetch(uDepth") != std::string::npos);
    // The glass pass leaves alpha below 1 in the scene texture: the window gets alpha 1.
    CHECK(frag.find(", 1.0);") != std::string::npos);

    std::ifstream vin(root / "shaders" / "post.vert");
    const std::string vert((std::istreambuf_iterator<char>(vin)), std::istreambuf_iterator<char>());
    // The triangle's uv is Mesh's third attribute, as in every mesh.
    STATIC_CHECK(Mesh::kUvLocation == 2);
    CHECK(vert.find("layout(location = 2) in vec2 aUv;") != std::string::npos);
    CHECK(vert.find("layout(location = 0) in vec3 aPos;") != std::string::npos);
}

TEST_CASE("setPost: the settings reach the post shader every frame, neutral by default",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const auto frame = [&] {
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitHud(s.b, Mat4::identity());
        (void)s.renderer.endFrame();
    };
    // The one upload of `location` this frame.
    const auto uploaded = [](GLint location) {
        std::array<float, 3> value{-1.0F, -1.0F, -1.0F};
        int count = 0;
        for (const PostUpload& u : g.postUploads) {
            if (u.location == location) {
                value = u.value;
                ++count;
            }
        }
        CHECK(count == 1);
        return value;
    };

    SECTION("the defaults change nothing: the scene reaches the window as it was drawn") {
        STATIC_CHECK(engine::PostSettings{}.vignette == 0.0F);
        STATIC_CHECK(engine::PostSettings{}.saturation == 1.0F);
        STATIC_CHECK(engine::PostSettings{}.contrast == 1.0F);
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.0F);
        CHECK(uploaded(kLocSaturation)[0] == 1.0F);
        CHECK(uploaded(kLocContrast)[0] == 1.0F);
        CHECK(uploaded(kLocTint) == std::array<float, 3>{1.0F, 1.0F, 1.0F});
    }
    SECTION("the outline is off by default, with its fade range and the camera's clip planes") {
        frame();
        CHECK(uploaded(kLocOutlineStrength)[0] == 0.0F);
        CHECK(uploaded(kLocOutlineStart)[0] == 20.0F);
        CHECK(uploaded(kLocOutlineEnd)[0] == 45.0F);
        CHECK(uploaded(kLocNear)[0] == s.camera.zNear);
        CHECK(uploaded(kLocFar)[0] == s.camera.zFar);
    }
    SECTION("the outline's settings go up as given") {
        s.renderer.setPost({.outline = 0.7F, .outlineStart = 12.0F, .outlineEnd = 30.0F});
        frame();
        CHECK(uploaded(kLocOutlineStrength)[0] == 0.7F);
        CHECK(uploaded(kLocOutlineStart)[0] == 12.0F);
        CHECK(uploaded(kLocOutlineEnd)[0] == 30.0F);
        CHECK(uploaded(kLocVignette)[0] == 0.0F); // and the grade stays neutral
    }
    SECTION("the clip planes are the camera's of this frame: depth becomes metres with them") {
        // The depth buffer was written with this frame's projection. Planes from another
        // camera would turn the same depth into another distance and move every line.
        s.camera.zNear = 0.5F;
        s.camera.zFar = 80.0F;
        frame();
        CHECK(uploaded(kLocNear)[0] == 0.5F);
        CHECK(uploaded(kLocFar)[0] == 80.0F);
        s.camera.zFar = 250.0F;
        frame();
        CHECK(uploaded(kLocNear)[0] == 0.5F);
        CHECK(uploaded(kLocFar)[0] == 250.0F);
    }
    SECTION("what setPost was given is what goes up") {
        s.renderer.setPost({.vignette = 0.35F,
                            .saturation = 1.15F,
                            .contrast = 1.1F,
                            .tint = v3(1.0F, 0.95F, 0.9F)});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.35F);
        CHECK(uploaded(kLocSaturation)[0] == 1.15F);
        CHECK(uploaded(kLocContrast)[0] == 1.1F);
        CHECK(uploaded(kLocTint) == std::array<float, 3>{1.0F, 0.95F, 0.9F});
    }
    SECTION("they are uploaded to the post program, before its draw") {
        s.renderer.setPost({.vignette = 0.5F});
        frame();
        REQUIRE(g.postDraws.size() == 1);
        REQUIRE(g.postUploads.size() == 9); // four of the grade, five of the outline
        for (const PostUpload& u : g.postUploads) {
            // glUniform goes to the current program: with another one current, a setting
            // would land on a mesh uniform that happens to share the location.
            CHECK(u.program == g.postDraws.front().program);
        }
        const auto vignette =
            std::ranges::find(g.trace, "Uniform1f " + std::to_string(kLocVignette));
        const auto triangle = "DrawArrays " + std::to_string(g.postDraws.front().vao);
        const auto sky = std::ranges::find(g.trace, triangle);
        REQUIRE(sky != g.trace.end());
        const auto post = std::find(sky + 1, g.trace.end(), triangle);
        REQUIRE(vignette != g.trace.end());
        REQUIRE(post != g.trace.end());
        CHECK(vignette < post);
    }
    SECTION("the settings are read every frame, and stay until changed") {
        s.renderer.setPost({.vignette = 0.8F});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.8F);
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.8F);
        s.renderer.setPost(engine::PostSettings{});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.0F);
    }
    SECTION("the meshes' own uniforms are untouched by them") {
        s.renderer.setPost({.vignette = 1.0F, .saturation = 0.0F, .contrast = 2.0F});
        frame();
        // The objects program's floats are still only the fog's: twice each, scene and overlays.
        CHECK(g.floats.size() == 4);
        for (const auto& [location, value] : g.floats) {
            CHECK((location == kLocFogStart || location == kLocFogEnd));
        }
        CHECK(g.vec3s.size() == 3); // light direction, eye, fog color
    }
}
