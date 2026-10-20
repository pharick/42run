#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

#include <GL/glcorearb.h>

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>

namespace engine {

class ShaderProgram {
public:
    // Reads, compiles and links vert + frag. On any failure prints "<path>: <info log>" to
    // stderr and returns nullopt. Needs a current GL context.
    [[nodiscard]] static std::optional<ShaderProgram> load(const std::filesystem::path& vert,
                                                           const std::filesystem::path& frag);

    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram(ShaderProgram&& other) noexcept;

    ~ShaderProgram();

    ShaderProgram& operator=(const ShaderProgram&) = delete;
    ShaderProgram& operator=(ShaderProgram&& other) noexcept;

    void use() const;
    [[nodiscard]] GLuint id() const noexcept;

    // Write to this program's uniforms. The program must be current (call use() first).
    // Names GLSL does not know (or optimised away) are cached as -1 and ignored.
    void setMat4(const std::string& name, const math::Mat4& value);
    void setVec3(const std::string& name, math::Vec3 value);
    void setFloat(const std::string& name, float value);
    void setInt(const std::string& name, int value);

    // Polls both files' mtimes. If either changed, rebuilds into a new program and swaps it in
    // only when compile + link succeed; otherwise prints the log and keeps the old program.
    // Returns true when a swap happened (uniform cache is reset then).
    bool reloadIfChanged();

private:
    ShaderProgram() = default;

    [[nodiscard]] GLint location(const std::string& name);

    // 0 on failure (log already printed). Shared by load() and reloadIfChanged().
    [[nodiscard]] static GLuint compileStage(GLenum type, const std::filesystem::path& path);
    [[nodiscard]] static GLuint buildProgram(const std::filesystem::path& vert,
                                             const std::filesystem::path& frag);

    GLuint program_{0};
    std::filesystem::path vertPath_;
    std::filesystem::path fragPath_;
    std::filesystem::file_time_type vertTime_;
    std::filesystem::file_time_type fragTime_;
    std::unordered_map<std::string, GLint> locations_;
};

} // namespace engine
