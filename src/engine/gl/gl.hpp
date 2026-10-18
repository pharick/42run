#pragma once

#include <GL/glcorearb.h>

#include <functional>
#include <vector>

#define GL_FUNCTIONS(X)                                                                            \
    X(GetString, PFNGLGETSTRINGPROC)                                                               \
    X(GetError, PFNGLGETERRORPROC)                                                                 \
    X(Enable, PFNGLENABLEPROC)                                                                     \
    X(Disable, PFNGLDISABLEPROC)                                                                   \
    X(Viewport, PFNGLVIEWPORTPROC)                                                                 \
    X(ClearColor, PFNGLCLEARCOLORPROC)                                                             \
    X(Clear, PFNGLCLEARPROC)                                                                       \
    X(GenBuffers, PFNGLGENBUFFERSPROC)                                                             \
    X(DeleteBuffers, PFNGLDELETEBUFFERSPROC)                                                       \
    X(BindBuffer, PFNGLBINDBUFFERPROC)                                                             \
    X(BufferData, PFNGLBUFFERDATAPROC)                                                             \
    X(GenVertexArrays, PFNGLGENVERTEXARRAYSPROC)                                                   \
    X(DeleteVertexArrays, PFNGLDELETEVERTEXARRAYSPROC)                                             \
    X(BindVertexArray, PFNGLBINDVERTEXARRAYPROC)                                                   \
    X(EnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC)                                   \
    X(VertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC)                                           \
    X(DrawArrays, PFNGLDRAWARRAYSPROC)                                                             \
    X(DrawElements, PFNGLDRAWELEMENTSPROC)                                                         \
    X(CreateShader, PFNGLCREATESHADERPROC)                                                         \
    X(ShaderSource, PFNGLSHADERSOURCEPROC)                                                         \
    X(CompileShader, PFNGLCOMPILESHADERPROC)                                                       \
    X(GetShaderiv, PFNGLGETSHADERIVPROC)                                                           \
    X(GetShaderInfoLog, PFNGLGETSHADERINFOLOGPROC)                                                 \
    X(DeleteShader, PFNGLDELETESHADERPROC)                                                         \
    X(CreateProgram, PFNGLCREATEPROGRAMPROC)                                                       \
    X(AttachShader, PFNGLATTACHSHADERPROC)                                                         \
    X(LinkProgram, PFNGLLINKPROGRAMPROC)                                                           \
    X(GetProgramiv, PFNGLGETPROGRAMIVPROC)                                                         \
    X(GetProgramInfoLog, PFNGLGETPROGRAMINFOLOGPROC)                                               \
    X(UseProgram, PFNGLUSEPROGRAMPROC)                                                             \
    X(DeleteProgram, PFNGLDELETEPROGRAMPROC)                                                       \
    X(GetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC)                                             \
    X(Uniform1i, PFNGLUNIFORM1IPROC)                                                               \
    X(Uniform1f, PFNGLUNIFORM1FPROC)                                                               \
    X(Uniform3fv, PFNGLUNIFORM3FVPROC)                                                             \
    X(UniformMatrix4fv, PFNGLUNIFORMMATRIX4FVPROC)

namespace gl {

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the function table, set once by
// load()
#define GL_DECLARE(name, type) extern type name;
GL_FUNCTIONS(GL_DECLARE)
#undef GL_DECLARE
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

using GetProcFn = std::function<void*(const char*)>;

// Resolves every pointer in GL_FUNCTIONS. Returns the names that resolved to null
// (e.g. "glGenBuffers"); empty means success. Needs a current context.
[[nodiscard]] std::vector<const char*> load(const GetProcFn& getProc);

// Drains glGetError(), printing "file:line: expr: GL_INVALID_ENUM" per error to stderr.
// Returns the number of errors found. Used by GL_CHECK; callable directly too.
int checkError(const char* expr, const char* file, int line) noexcept;

} // namespace gl

#ifndef NDEBUG
#define GL_CHECK(expr)                                                                             \
    do {                                                                                           \
        expr;                                                                                      \
        ::gl::checkError(#expr, __FILE__, __LINE__);                                               \
    } while (0)
#else
#define GL_CHECK(expr)                                                                             \
    do {                                                                                           \
        expr;                                                                                      \
    } while (0)
#endif
