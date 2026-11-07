#include "engine/shader.hpp"

#include "engine/gl/gl.hpp"
#include "engine/io.hpp"

#include <iostream>
#include <system_error>
#include <utility>

namespace engine {

namespace {

std::string infoLog(GLuint object, PFNGLGETSHADERIVPROC getiv,
                    PFNGLGETSHADERINFOLOGPROC getInfoLog) {
    GLint infoLogLength{};
    GL_CHECK(getiv(object, GL_INFO_LOG_LENGTH, &infoLogLength));
    if (infoLogLength == 0) {
        return {};
    }
    std::string log(static_cast<std::size_t>(infoLogLength), '\0');
    GLsizei actualLength{};
    GL_CHECK(getInfoLog(object, infoLogLength, &actualLength, log.data()));
    log.resize(static_cast<std::size_t>(actualLength));
    log.erase(log.find_last_not_of("\r\n") + 1);
    return log;
}

std::string shaderLog(GLuint shader) {
    return infoLog(shader, gl::GetShaderiv, gl::GetShaderInfoLog);
}

std::string programLog(GLuint program) {
    return infoLog(program, gl::GetProgramiv, gl::GetProgramInfoLog);
}

} // namespace

std::optional<ShaderProgram> ShaderProgram::load(const std::filesystem::path& vert,
                                                 const std::filesystem::path& frag) {
    ShaderProgram p;
    p.program_ = buildProgram(vert, frag);
    if (p.program_ == 0) {
        return std::nullopt;
    }
    p.vertPath_ = vert;
    p.fragPath_ = frag;

    std::error_code ec;
    p.vertTime_ = std::filesystem::last_write_time(vert, ec);
    p.fragTime_ = std::filesystem::last_write_time(frag, ec);

    return p;
}

ShaderProgram::ShaderProgram(ShaderProgram&& other) noexcept
    : program_{std::exchange(other.program_, 0)}, vertPath_{std::move(other.vertPath_)},
      fragPath_{std::move(other.fragPath_)}, vertTime_{other.vertTime_}, fragTime_{other.fragTime_},
      locations_{std::move(other.locations_)} {}

ShaderProgram::~ShaderProgram() {
    release();
}

ShaderProgram& ShaderProgram::operator=(ShaderProgram&& other) noexcept {
    if (this != &other) {
        release();

        program_ = std::exchange(other.program_, 0);
        vertPath_ = std::move(other.vertPath_);
        fragPath_ = std::move(other.fragPath_);
        vertTime_ = other.vertTime_;
        fragTime_ = other.fragTime_;
        locations_ = std::move(other.locations_);

        other.program_ = 0;
    }
    return *this;
}

void ShaderProgram::use() const {
    GL_CHECK(gl::UseProgram(program_));
}

GLuint ShaderProgram::id() const noexcept {
    return program_;
}

void ShaderProgram::setMat4(std::string_view name, const math::Mat4& value) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::UniformMatrix4fv(loc, 1, GL_FALSE, value.data()));
    }
}

void ShaderProgram::setVec3(std::string_view name, math::Vec3 value) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::Uniform3f(loc, value.x, value.y, value.z));
    }
}

void ShaderProgram::setVec3Array(std::string_view name, std::span<const math::Vec3> values) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::Uniform3fv(loc, static_cast<GLsizei>(values.size()),
                                reinterpret_cast<const GLfloat*>(values.data())));
    }
}

void ShaderProgram::setVec4Array(std::string_view name, std::span<const math::Vec4> values) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::Uniform4fv(loc, static_cast<GLsizei>(values.size()),
                                reinterpret_cast<const GLfloat*>(values.data())));
    }
}

void ShaderProgram::setFloat(std::string_view name, float value) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::Uniform1f(loc, value));
    }
}

void ShaderProgram::setInt(std::string_view name, int value) {
    const GLint loc = location(name);
    if (loc != -1) {
        GL_CHECK(gl::Uniform1i(loc, value));
    }
}

bool ShaderProgram::reloadIfChanged() {
    std::error_code ec;

    const auto newVertTime = std::filesystem::last_write_time(vertPath_, ec);
    if (ec) {
        return false;
    }

    const auto newFragTime = std::filesystem::last_write_time(fragPath_, ec);
    if (ec) {
        return false;
    }

    if (newVertTime == vertTime_ && newFragTime == fragTime_) {
        return false;
    }

    vertTime_ = newVertTime;
    fragTime_ = newFragTime;

    const GLuint newProgram = buildProgram(vertPath_, fragPath_);
    if (newProgram == 0) {
        std::cerr << vertPath_.string() << " + " << fragPath_.string()
                  << ": keeping old program due to compile/link failure\n";
        return false;
    }

    release();
    program_ = newProgram;

    std::cout << "reloaded " << vertPath_.filename().string() << " + "
              << fragPath_.filename().string() << "\n";

    return true;
}

void ShaderProgram::release() noexcept {
    if (program_ != 0) {
        GL_CHECK(gl::DeleteProgram(program_));
        program_ = 0;
    }
    locations_.clear(); // uniform locations are program-specific, so clear the cache
}

GLint ShaderProgram::location(std::string_view name) {
    if (const auto it = locations_.find(name); it != locations_.end()) {
        return it->second;
    }
    std::string key{name};
    const GLint loc = gl::GetUniformLocation(program_, key.c_str());
    return locations_.try_emplace(std::move(key), loc).first->second;
}

GLuint ShaderProgram::compileStage(GLenum type, const std::filesystem::path& path) {
    std::error_code ec;
    const std::optional<std::string> fileContent = readTextFile(path, ec);
    if (!fileContent) {
        std::cerr << readFileError(path, ec) << "\n";
        return 0;
    }

    const GLuint shader = gl::CreateShader(type);
    if (shader == 0) {
        std::cerr << path.string() << ": failed to create shader\n";
        return 0;
    }

    const char* src = fileContent->data();
    const auto len = static_cast<GLint>(fileContent->size());
    GL_CHECK(gl::ShaderSource(shader, 1, &src, &len));
    GL_CHECK(gl::CompileShader(shader));

    GLint success{};
    GL_CHECK(gl::GetShaderiv(shader, GL_COMPILE_STATUS, &success));
    if (success == GL_FALSE) {
        std::cerr << path.string() << ": " << shaderLog(shader) << "\n";
        gl::DeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint ShaderProgram::buildProgram(const std::filesystem::path& vert,
                                   const std::filesystem::path& frag) {
    const GLuint vertShader = compileStage(GL_VERTEX_SHADER, vert);
    if (vertShader == 0) {
        return 0;
    }

    const GLuint fragShader = compileStage(GL_FRAGMENT_SHADER, frag);
    if (fragShader == 0) {
        GL_CHECK(gl::DeleteShader(vertShader));
        return 0;
    }

    const GLuint program = gl::CreateProgram();
    if (program == 0) {
        GL_CHECK(gl::DeleteShader(vertShader));
        GL_CHECK(gl::DeleteShader(fragShader));
        return 0;
    }

    GL_CHECK(gl::AttachShader(program, vertShader));
    GL_CHECK(gl::AttachShader(program, fragShader));

    GL_CHECK(gl::LinkProgram(program));

    GLint success{};
    GL_CHECK(gl::GetProgramiv(program, GL_LINK_STATUS, &success));
    if (success == GL_FALSE) {
        std::cerr << vert.string() << " + " << frag.string() << ": " << programLog(program) << "\n";
        GL_CHECK(gl::DeleteProgram(program));
        GL_CHECK(gl::DeleteShader(vertShader));
        GL_CHECK(gl::DeleteShader(fragShader));
        return 0;
    }

    GL_CHECK(gl::DetachShader(program, vertShader));
    GL_CHECK(gl::DetachShader(program, fragShader));

    GL_CHECK(gl::DeleteShader(vertShader));
    GL_CHECK(gl::DeleteShader(fragShader));

    return program;
}

} // namespace engine