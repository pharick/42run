// M1.3: engine::ShaderProgram driven through a fake GL function table. No context: the gl::*
// pointers are pointed at scripted stand-ins that record calls and report compile/link results.
// Real GLSL compilation is exercised by the game itself from M1.4 on.

#include "engine/gl/gl.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/shader.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::ShaderProgram;

namespace {

// ------------------------------------------------------------------ fake GL
struct FakeGl {
    // Scripted behaviour.
    std::set<GLenum> failingStages; // stage types whose compile reports GL_FALSE
    bool linkOk{true};
    // Real drivers terminate their logs with a newline (Apple, Mesa); the fakes do the same.
    std::string compileLog{"ERROR: 0:3: 'oops' : syntax error, unexpected IDENTIFIER\n"};
    std::string linkLog{"error: fragment shader input 'vColor' has no matching output\n"};
    std::map<std::string, GLint> uniforms; // name -> location; anything else is -1

    // Observed behaviour.
    GLuint nextId{1};
    std::set<GLuint> liveShaders;
    std::set<GLuint> livePrograms;
    std::map<GLuint, GLenum> shaderTypes;
    std::map<GLuint, std::string> sources;
    std::map<GLuint, std::vector<GLuint>> attached;
    std::map<GLuint, std::vector<GLuint>> detached;
    GLuint currentProgram{0};
    int createShaderCalls{0};
    int getUniformLocationCalls{0};
    std::vector<std::pair<GLint, std::array<float, 16>>> mat4s;
    std::vector<GLboolean> mat4Transpose;
    std::vector<std::pair<GLint, std::array<float, 3>>> vec3s;
    std::vector<std::pair<GLint, std::vector<std::array<float, 3>>>> vec3Arrays;
    std::vector<std::pair<GLint, std::vector<std::array<float, 4>>>> vec4Arrays;
    std::vector<std::pair<GLint, float>> floats;
    std::vector<std::pair<GLint, int>> ints;
};

// Test fixture, reset by installFakeGl(). Two suppressions, one per line, so clang-format
// cannot wrap a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

void copyLog(const std::string& log, GLsizei bufSize, GLsizei* length, GLchar* out) {
    const std::size_t room = bufSize > 0 ? static_cast<std::size_t>(bufSize) - 1 : 0;
    const std::size_t n = std::min(log.size(), room);
    if (n > 0) {
        std::memcpy(out, log.data(), n);
    }
    if (bufSize > 0) {
        out[n] = '\0';
    }
    if (length != nullptr) {
        *length = static_cast<GLsizei>(n);
    }
}

GLuint APIENTRY fakeCreateShader(GLenum type) {
    ++g.createShaderCalls;
    const GLuint id = g.nextId++;
    g.liveShaders.insert(id);
    g.shaderTypes[id] = type;
    return id;
}

void APIENTRY fakeShaderSource(GLuint shader, GLsizei count, const GLchar* const* string,
                               const GLint* length) {
    std::string src;
    for (GLsizei i = 0; i < count; ++i) {
        if (length == nullptr || length[i] < 0) {
            src.append(string[i]); // NUL-terminated by contract
        } else {
            src.append(string[i], static_cast<std::size_t>(length[i]));
        }
    }
    g.sources[shader] = src;
}

void APIENTRY fakeCompileShader(GLuint /*shader*/) {}

bool stageFails(GLuint shader) {
    return g.failingStages.contains(g.shaderTypes[shader]);
}

void APIENTRY fakeGetShaderiv(GLuint shader, GLenum pname, GLint* params) {
    if (pname == GL_COMPILE_STATUS) {
        *params = stageFails(shader) ? GL_FALSE : GL_TRUE;
    } else if (pname == GL_INFO_LOG_LENGTH) {
        *params = stageFails(shader) ? static_cast<GLint>(g.compileLog.size() + 1) : 0;
    }
}

void APIENTRY fakeGetShaderInfoLog(GLuint /*shader*/, GLsizei bufSize, GLsizei* length,
                                   GLchar* infoLog) {
    copyLog(g.compileLog, bufSize, length, infoLog);
}

void APIENTRY fakeDeleteShader(GLuint shader) {
    g.liveShaders.erase(shader);
}

GLuint APIENTRY fakeCreateProgram() {
    const GLuint id = g.nextId++;
    g.livePrograms.insert(id);
    return id;
}

void APIENTRY fakeAttachShader(GLuint program, GLuint shader) {
    g.attached[program].push_back(shader);
}

void APIENTRY fakeDetachShader(GLuint program, GLuint shader) {
    g.detached[program].push_back(shader); // `attached` keeps the history for the assertions
}

void APIENTRY fakeLinkProgram(GLuint /*program*/) {}

void APIENTRY fakeGetProgramiv(GLuint /*program*/, GLenum pname, GLint* params) {
    if (pname == GL_LINK_STATUS) {
        *params = g.linkOk ? GL_TRUE : GL_FALSE;
    } else if (pname == GL_INFO_LOG_LENGTH) {
        *params = g.linkOk ? 0 : static_cast<GLint>(g.linkLog.size() + 1);
    }
}

void APIENTRY fakeGetProgramInfoLog(GLuint /*program*/, GLsizei bufSize, GLsizei* length,
                                    GLchar* infoLog) {
    copyLog(g.linkLog, bufSize, length, infoLog);
}

void APIENTRY fakeUseProgram(GLuint program) {
    g.currentProgram = program;
}

void APIENTRY fakeDeleteProgram(GLuint program) {
    g.livePrograms.erase(program);
}

GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* name) {
    ++g.getUniformLocationCalls;
    const auto it = g.uniforms.find(name);
    return it == g.uniforms.end() ? -1 : it->second;
}

void APIENTRY fakeUniform1i(GLint location, GLint v0) {
    g.ints.emplace_back(location, v0);
}

void APIENTRY fakeUniform1f(GLint location, GLfloat v0) {
    g.floats.emplace_back(location, v0);
}

void APIENTRY fakeUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2) {
    g.vec3s.emplace_back(location, std::array<float, 3>{v0, v1, v2});
}

void APIENTRY fakeUniform3fv(GLint location, GLsizei count, const GLfloat* value) {
    const auto n = static_cast<std::size_t>(count);
    std::vector<std::array<float, 3>> values;
    values.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        values.push_back({value[3 * i], value[(3 * i) + 1], value[(3 * i) + 2]});
    }
    g.vec3Arrays.emplace_back(location, std::move(values));
}

void APIENTRY fakeUniform4fv(GLint location, GLsizei count, const GLfloat* value) {
    const auto n = static_cast<std::size_t>(count);
    std::vector<std::array<float, 4>> values;
    values.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        values.push_back(
            {value[4 * i], value[(4 * i) + 1], value[(4 * i) + 2], value[(4 * i) + 3]});
    }
    g.vec4Arrays.emplace_back(location, std::move(values));
}

void APIENTRY fakeUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose,
                                   const GLfloat* value) {
    REQUIRE(count == 1);
    std::array<float, 16> m{};
    std::copy_n(value, m.size(), m.begin());
    g.mat4s.emplace_back(location, m);
    g.mat4Transpose.push_back(transpose);
}

GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR; // GL_CHECK drains this in Debug builds
}

// Fresh scripted state and the fakes installed into the loader table.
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
    gl::GetError = &fakeGetError;
}

// ------------------------------------------------------------------ files on disk
constexpr std::string_view kVert = "#version 410 core\n"
                                   "layout(location = 0) in vec3 aPos;\n"
                                   "uniform mat4 uModel;\n"
                                   "void main() { gl_Position = uModel * vec4(aPos, 1.0); }\n";
constexpr std::string_view kFrag = "#version 410 core\n"
                                   "out vec4 fragColor;\n"
                                   "void main() { fragColor = vec4(1.0); }\n";

void writeFile(const fs::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

// Deterministic "the editor saved the file": set a strictly increasing mtime instead of sleeping.
// Absolute, not relative to the file's current time: two writes within ~15 ms share the same
// file time on Windows, so "+2 s from the current mtime" could collide across rewrites.
int g_bumps = 0; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

void bumpMtime(const fs::path& path) {
    std::error_code ec;
    const auto t = fs::file_time_type::clock::now() + std::chrono::minutes(++g_bumps);
    fs::last_write_time(path, t, ec);
    REQUIRE_FALSE(ec);
}

struct ShaderFiles {
    fs::path dir;
    fs::path vert;
    fs::path frag;

    ShaderFiles() {
        std::error_code ec;
        dir = fs::temp_directory_path(ec) / "42run_test_shader";
        fs::create_directories(dir, ec);
        vert = dir / "test.vert";
        frag = dir / "test.frag";
        writeFile(vert, kVert);
        writeFile(frag, kFrag);
    }
    ~ShaderFiles() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    ShaderFiles(const ShaderFiles&) = delete;
    ShaderFiles& operator=(const ShaderFiles&) = delete;
    ShaderFiles(ShaderFiles&&) = delete;
    ShaderFiles& operator=(ShaderFiles&&) = delete;
};

// ShaderProgram::load or a failed test; also what clang-tidy's optional-access check accepts.
ShaderProgram loadOrFail(const ShaderFiles& files) {
    auto program = ShaderProgram::load(files.vert, files.frag);
    REQUIRE(program.has_value());
    if (!program.has_value()) {
        std::abort(); // unreachable: REQUIRE above throws; noreturn keeps clang-tidy's flow
                      // analysis happy
    }
    return std::move(*program);
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

// ------------------------------------------------------------------ tests
TEST_CASE("load compiles both stages with the exact file bytes and links them",
          "[engine][shader]") {
    installFakeGl();
    const ShaderFiles files;

    const ShaderProgram program = loadOrFail(files);
    CHECK(program.id() != 0);
    CHECK(g.livePrograms == std::set<GLuint>{program.id()});
    CHECK(g.liveShaders.empty()); // deleted after a successful link

    // Two stages of the right types, attached to this program.
    REQUIRE(g.attached[program.id()].size() == 2);
    const GLuint vs = g.attached[program.id()][0];
    const GLuint fsh = g.attached[program.id()][1];
    CHECK(g.shaderTypes[vs] == GL_VERTEX_SHADER);
    CHECK(g.shaderTypes[fsh] == GL_FRAGMENT_SHADER);

    // The source reaches the driver byte for byte (no missing/extra terminator).
    CHECK(g.sources[vs] == std::string(kVert));
    CHECK(g.sources[fsh] == std::string(kFrag));
}

TEST_CASE("load fails cleanly", "[engine][shader]") {
    installFakeGl();
    const ShaderFiles files;

    SECTION("compile error: nullopt, the file name and the GLSL log on stderr, nothing leaked") {
        g.failingStages = {GL_FRAGMENT_SHADER};
        const CaptureStderr err;
        const auto program = ShaderProgram::load(files.vert, files.frag);
        CHECK_FALSE(program.has_value());
        INFO("stderr: " << err.str());
        CHECK(contains(err.str(), files.frag.filename().string()));
        CHECK(contains(err.str(), "syntax error, unexpected IDENTIFIER"));
        CHECK_FALSE(contains(err.str(), "\n\n")); // the log's own newline is trimmed, no blank line
        CHECK(g.liveShaders.empty());  // the vertex shader that compiled fine is cleaned up too
        CHECK(g.livePrograms.empty()); // no program was created
    }

    SECTION("link error: nullopt, the program log on stderr, nothing leaked") {
        g.linkOk = false;
        const CaptureStderr err;
        const auto program = ShaderProgram::load(files.vert, files.frag);
        CHECK_FALSE(program.has_value());
        INFO("stderr: " << err.str());
        CHECK(contains(err.str(), "has no matching output"));
        CHECK_FALSE(contains(err.str(), "\n\n"));
        CHECK(contains(err.str(), files.vert.filename().string()));
        CHECK(contains(err.str(), files.frag.filename().string()));
        CHECK(g.liveShaders.empty());
        CHECK(g.livePrograms.empty());
    }

    SECTION("missing file: nullopt before any GL object exists") {
        const CaptureStderr err;
        const auto program = ShaderProgram::load(files.dir / "nope.vert", files.frag);
        CHECK_FALSE(program.has_value());
        CHECK(contains(err.str(), "nope.vert"));
        CHECK(g.createShaderCalls == 0);
        CHECK(g.livePrograms.empty());
    }
}

TEST_CASE("use binds; uniforms are looked up once per name and unknown names are skipped",
          "[engine][shader]") {
    installFakeGl();
    const ShaderFiles files;
    g.uniforms = {{"uModel", 3}, {"uColor", 7},   {"uTime", 1}, {"uTex", 0},
                  {"uZones", 9}, {"uLights", 11}, {"uRect", 13}};

    ShaderProgram program = loadOrFail(files);
    program.use();
    CHECK(g.currentProgram == program.id());

    const math::Mat4 model = math::translate(math::Vec3(1.0F, 2.0F, 3.0F));
    program.setMat4("uModel", model);
    program.setMat4("uModel", model);
    program.setVec3("uColor", math::Vec3(0.1F, 0.2F, 0.3F));
    program.setFloat("uTime", 4.5F);
    program.setInt("uTex", 2);
    program.setFloat("uMissing", 1.0F);
    program.setFloat("uMissing", 2.0F);
    const std::array<math::Vec3, 2> zones{math::Vec3(1.0F, 2.0F, 3.0F),
                                          math::Vec3(4.0F, 5.0F, 6.0F)};
    program.setVec3Array("uZones", zones);
    program.setVec3Array("uZones", {});
    program.setVec3Array("uMissingArray", zones);
    const std::array<math::Vec4, 2> lights{math::Vec4(1.0F, 2.0F, 3.0F, 4.0F),
                                           math::Vec4(5.0F, 6.0F, 7.0F, 8.0F)};
    program.setVec4Array("uLights", lights);
    program.setVec4Array("uLights", {});
    program.setVec4Array("uMissingLights", lights);
    program.setVec4("uRect", math::Vec4(10.0F, 26.0F, 44.0F, 7.0F));
    program.setVec4("uMissingRect", math::Vec4(1.0F, 2.0F, 3.0F, 4.0F));

    // 11 distinct names, 16 set calls: the cache answers the repeats, including the -1.
    CHECK(g.getUniformLocationCalls == 11);

    REQUIRE(g.mat4s.size() == 2);
    CHECK(g.mat4s[0].first == 3);
    CHECK(g.mat4s[0].second == model.m); // column-major bytes as stored
    CHECK(g.mat4Transpose[0] == static_cast<GLboolean>(GL_FALSE));

    REQUIRE(g.vec3s.size() == 1);
    CHECK(g.vec3s[0] == std::pair<GLint, std::array<float, 3>>{7, {0.1F, 0.2F, 0.3F}});
    REQUIRE(g.floats.size() == 1); // the two uMissing calls never reached the driver
    CHECK(g.floats[0] == std::pair<GLint, float>{1, 4.5F});
    REQUIRE(g.ints.size() == 1);
    CHECK(g.ints[0] == std::pair<GLint, int>{0, 2});
    // An array goes through Uniform3fv with its count, an empty span as a count of 0; the
    // unknown array name never reaches the driver.
    REQUIRE(g.vec3Arrays.size() == 2);
    CHECK(g.vec3Arrays[0].first == 9);
    CHECK(g.vec3Arrays[0].second ==
          std::vector<std::array<float, 3>>{{1.0F, 2.0F, 3.0F}, {4.0F, 5.0F, 6.0F}});
    CHECK(g.vec3Arrays[1].first == 9);
    CHECK(g.vec3Arrays[1].second.empty());
    // A single vec4 (M4.17a) goes through Uniform4fv too, with a count of 1: the loader has no
    // Uniform4f. The unknown name never reaches the driver.
    REQUIRE(g.vec4Arrays.size() == 3);
    CHECK(g.vec4Arrays[0].first == 11);
    CHECK(g.vec4Arrays[0].second ==
          std::vector<std::array<float, 4>>{{1.0F, 2.0F, 3.0F, 4.0F}, {5.0F, 6.0F, 7.0F, 8.0F}});
    CHECK(g.vec4Arrays[1].second.empty());
    CHECK(g.vec4Arrays[2].first == 13);
    CHECK(g.vec4Arrays[2].second == std::vector<std::array<float, 4>>{{10.0F, 26.0F, 44.0F, 7.0F}});
}

TEST_CASE("reloadIfChanged swaps on success and keeps the old program on failure",
          "[engine][shader]") {
    installFakeGl();
    const ShaderFiles files;
    g.uniforms = {{"uModel", 3}};

    ShaderProgram program = loadOrFail(files);
    const GLuint first = program.id();

    SECTION("untouched files: nothing happens") {
        const int shadersBefore = g.createShaderCalls;
        CHECK_FALSE(program.reloadIfChanged());
        CHECK(program.id() == first);
        CHECK(g.createShaderCalls == shadersBefore);
    }

    SECTION("edited file: new program, old one deleted, uniform cache reset") {
        program.use();
        program.setMat4("uModel", math::Mat4::identity());
        CHECK(g.getUniformLocationCalls == 1);

        bumpMtime(files.frag);
        CHECK(program.reloadIfChanged());
        CHECK(program.id() != first);
        CHECK(g.livePrograms == std::set<GLuint>{program.id()});
        CHECK(g.liveShaders.empty());

        program.use();
        program.setMat4("uModel", math::Mat4::identity());
        CHECK(g.getUniformLocationCalls == 2); // looked up again for the new program

        CHECK_FALSE(program.reloadIfChanged()); // settled
    }

    SECTION("both files edited in one frame: one rebuild, and the next poll is quiet") {
        bumpMtime(files.vert);
        bumpMtime(files.frag);
        const int shadersBefore = g.createShaderCalls;
        CHECK(program.reloadIfChanged());
        CHECK(program.id() != first);
        CHECK(g.createShaderCalls == shadersBefore + 2); // one stage each, once
        CHECK_FALSE(program.reloadIfChanged());          // the second file's time was taken too
        CHECK(g.createShaderCalls == shadersBefore + 2);
    }

    SECTION("broken edit: log printed once, old program survives, no retry every frame") {
        g.failingStages = {GL_FRAGMENT_SHADER};
        writeFile(files.frag, "#version 410 core\nvoid main() { oops }\n");
        bumpMtime(files.frag);

        const CaptureStderr err;
        CHECK_FALSE(program.reloadIfChanged());
        CHECK(program.id() == first);
        CHECK(g.livePrograms == std::set<GLuint>{first});
        CHECK(g.liveShaders.empty());
        CHECK(contains(err.str(), "syntax error, unexpected IDENTIFIER"));
        CHECK(contains(err.str(), files.frag.filename().string()));

        const int shadersBefore = g.createShaderCalls;
        CHECK_FALSE(program.reloadIfChanged());
        CHECK(g.createShaderCalls == shadersBefore); // the failed version is not rebuilt again

        // Fixing the file is picked up.
        g.failingStages.clear();
        writeFile(files.frag, kFrag);
        bumpMtime(files.frag);
        CHECK(program.reloadIfChanged());
        CHECK(program.id() != first);
    }

    SECTION("file briefly missing (editor save-and-rename): no rebuild, no crash") {
        std::error_code ec;
        fs::remove(files.frag, ec);
        REQUIRE_FALSE(ec);
        CHECK_FALSE(program.reloadIfChanged());
        CHECK(program.id() == first);

        writeFile(files.frag, kFrag);
        bumpMtime(files.frag);
        CHECK(program.reloadIfChanged());
    }
}

TEST_CASE("ShaderProgram owns exactly one GL program across moves and destruction",
          "[engine][shader]") {
    installFakeGl();
    const ShaderFiles files;

    {
        auto a = std::make_unique<ShaderProgram>(loadOrFail(files));
        const GLuint idA = a->id();

        ShaderProgram b(std::move(*a));
        a.reset(); // destroying the moved-from object must not delete the program
        CHECK(b.id() == idA);
        CHECK(g.livePrograms == std::set<GLuint>{idA});

        ShaderProgram c = loadOrFail(files);
        const GLuint idC = c.id();
        CHECK(g.livePrograms == std::set<GLuint>{idA, idC});

        c = std::move(b); // c's own program goes, c now owns idA, b owns nothing
        CHECK(c.id() == idA);
        CHECK(g.livePrograms == std::set<GLuint>{idA});
    }
    CHECK(g.livePrograms.empty()); // every owner is gone
}
