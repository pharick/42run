#pragma once

#include "engine/io/file_watch.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

#include <GL/glcorearb.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

namespace engine {

/**
 * A linked GLSL program from a vertex and a fragment shader file, with a uniform location cache
 * and hot reload. Owns the GL object; moves transfer it. Needs a current GL context.
 */
class ShaderProgram {
public:
    /**
     * Reads, compiles and links `vert` + `frag`. On any failure prints "<path>: <info log>" to
     * stderr and returns nullopt.
     */
    [[nodiscard]] static std::optional<ShaderProgram> load(const std::filesystem::path& vert,
                                                           const std::filesystem::path& frag);

    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram(ShaderProgram&& other) noexcept;

    ~ShaderProgram();

    ShaderProgram& operator=(const ShaderProgram&) = delete;
    ShaderProgram& operator=(ShaderProgram&& other) noexcept;

    /** Makes this the current program. */
    void use() const;
    [[nodiscard]] GLuint id() const noexcept;

    /**
     * The setters write a uniform of this program, which must be current (call `use()` first).
     * Names GLSL does not know, or optimised away, are cached as -1 and ignored.
     */
    void setMat4(std::string_view name, const math::Mat4& value);
    void setVec3(std::string_view name, math::Vec3 value);
    void setVec4(std::string_view name, math::Vec4 value);
    void setVec3Array(std::string_view name, std::span<const math::Vec3> values);
    void setVec4Array(std::string_view name, std::span<const math::Vec4> values);
    void setFloat(std::string_view name, float value);
    void setInt(std::string_view name, int value);

    /**
     * Polls both files' mtimes. If either changed, rebuilds into a new program and swaps it in
     * only when compile + link succeed; otherwise prints the log and keeps the old program.
     * Returns true when a swap happened (the uniform cache is reset then).
     */
    bool reloadIfChanged();

private:
    ShaderProgram(const std::filesystem::path& vert, const std::filesystem::path& frag);

    /** Deletes the program, zeroes the handle and clears the uniform cache. */
    void release() noexcept;

    /** Cached glGetUniformLocation; -1 for names GLSL does not know. */
    [[nodiscard]] GLint location(std::string_view name);

    /** Compiles one stage from `path`; 0 on failure (log already printed). */
    [[nodiscard]] static GLuint compileStage(GLenum type, const std::filesystem::path& path);
    /**
     * Compiles and links both stages; 0 on failure (log already printed). Shared by load() and
     * reloadIfChanged().
     */
    [[nodiscard]] static GLuint buildProgram(const std::filesystem::path& vert,
                                             const std::filesystem::path& frag);

    /** A string hash that takes a string_view, so a lookup by name builds no std::string. */
    struct TransparentStringHash {
        using is_transparent = void;
        [[nodiscard]] std::size_t operator()(std::string_view s) const noexcept {
            return std::hash<std::string_view>{}(s);
        }
    };

    GLuint program_{0};
    FileWatch vertWatch_;
    FileWatch fragWatch_;
    std::unordered_map<std::string, GLint, TransparentStringHash, std::equal_to<>> locations_;
};

} // namespace engine
