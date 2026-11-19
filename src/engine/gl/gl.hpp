#pragma once

#include <GL/glcorearb.h>

#include <functional>
#include <vector>

/** X-macro table of every GL entry point 42run uses: X(name, pointer type). */
#define GL_FUNCTIONS(X)                                                                            \
    X(ActiveTexture, PFNGLACTIVETEXTUREPROC)                                                       \
    X(AttachShader, PFNGLATTACHSHADERPROC)                                                         \
    X(BindBuffer, PFNGLBINDBUFFERPROC)                                                             \
    X(BindFramebuffer, PFNGLBINDFRAMEBUFFERPROC)                                                   \
    X(BindTexture, PFNGLBINDTEXTUREPROC)                                                           \
    X(BindVertexArray, PFNGLBINDVERTEXARRAYPROC)                                                   \
    X(BlendFunc, PFNGLBLENDFUNCPROC)                                                               \
    X(BufferData, PFNGLBUFFERDATAPROC)                                                             \
    X(CheckFramebufferStatus, PFNGLCHECKFRAMEBUFFERSTATUSPROC)                                     \
    X(Clear, PFNGLCLEARPROC)                                                                       \
    X(ClearColor, PFNGLCLEARCOLORPROC)                                                             \
    X(CompileShader, PFNGLCOMPILESHADERPROC)                                                       \
    X(CreateProgram, PFNGLCREATEPROGRAMPROC)                                                       \
    X(CreateShader, PFNGLCREATESHADERPROC)                                                         \
    X(DeleteBuffers, PFNGLDELETEBUFFERSPROC)                                                       \
    X(DeleteFramebuffers, PFNGLDELETEFRAMEBUFFERSPROC)                                             \
    X(DeleteProgram, PFNGLDELETEPROGRAMPROC)                                                       \
    X(DeleteShader, PFNGLDELETESHADERPROC)                                                         \
    X(DeleteTextures, PFNGLDELETETEXTURESPROC)                                                     \
    X(DeleteVertexArrays, PFNGLDELETEVERTEXARRAYSPROC)                                             \
    X(DepthMask, PFNGLDEPTHMASKPROC)                                                               \
    X(DetachShader, PFNGLDETACHSHADERPROC)                                                         \
    X(Disable, PFNGLDISABLEPROC)                                                                   \
    X(DrawArrays, PFNGLDRAWARRAYSPROC)                                                             \
    X(DrawBuffers, PFNGLDRAWBUFFERSPROC)                                                           \
    X(DrawElements, PFNGLDRAWELEMENTSPROC)                                                         \
    X(Enable, PFNGLENABLEPROC)                                                                     \
    X(EnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC)                                   \
    X(FramebufferTexture2D, PFNGLFRAMEBUFFERTEXTURE2DPROC)                                         \
    X(GenBuffers, PFNGLGENBUFFERSPROC)                                                             \
    X(GenFramebuffers, PFNGLGENFRAMEBUFFERSPROC)                                                   \
    X(GenTextures, PFNGLGENTEXTURESPROC)                                                           \
    X(GenVertexArrays, PFNGLGENVERTEXARRAYSPROC)                                                   \
    X(GetError, PFNGLGETERRORPROC)                                                                 \
    X(GetProgramInfoLog, PFNGLGETPROGRAMINFOLOGPROC)                                               \
    X(GetProgramiv, PFNGLGETPROGRAMIVPROC)                                                         \
    X(GetShaderInfoLog, PFNGLGETSHADERINFOLOGPROC)                                                 \
    X(GetShaderiv, PFNGLGETSHADERIVPROC)                                                           \
    X(GetString, PFNGLGETSTRINGPROC)                                                               \
    X(GetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC)                                             \
    X(LinkProgram, PFNGLLINKPROGRAMPROC)                                                           \
    X(PixelStorei, PFNGLPIXELSTOREIPROC)                                                           \
    X(PolygonMode, PFNGLPOLYGONMODEPROC)                                                           \
    X(ShaderSource, PFNGLSHADERSOURCEPROC)                                                         \
    X(TexImage2D, PFNGLTEXIMAGE2DPROC)                                                             \
    X(TexParameteri, PFNGLTEXPARAMETERIPROC)                                                       \
    X(Uniform1f, PFNGLUNIFORM1FPROC)                                                               \
    X(Uniform1i, PFNGLUNIFORM1IPROC)                                                               \
    X(Uniform3f, PFNGLUNIFORM3FPROC)                                                               \
    X(Uniform3fv, PFNGLUNIFORM3FVPROC)                                                             \
    X(Uniform4fv, PFNGLUNIFORM4FVPROC)                                                             \
    X(UniformMatrix4fv, PFNGLUNIFORMMATRIX4FVPROC)                                                 \
    X(UseProgram, PFNGLUSEPROGRAMPROC)                                                             \
    X(VertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC)                                           \
    X(Viewport, PFNGLVIEWPORTPROC)

namespace gl {

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the GL table, set by load()
#define GL_DECLARE(name, type) extern type name;
GL_FUNCTIONS(GL_DECLARE)
#undef GL_DECLARE
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

/** The platform's proc lookup: GL function name to pointer, null when unknown. */
using GetProcFn = std::function<void*(const char*)>;

/**
 * Resolves every pointer in GL_FUNCTIONS through `getProc`. Returns the names that resolved to
 * null (e.g. "glGenBuffers"); empty means success. Needs a current GL context.
 */
[[nodiscard]] std::vector<const char*> load(const GetProcFn& getProc);

/** The most errors one checkError reads and prints. */
inline constexpr int kMaxErrorsPerCheck{16};

/**
 * Drains glGetError(), at most kMaxErrorsPerCheck of them, printing "file:line: expr:
 * GL_INVALID_ENUM" per error to stderr. Returns the number of errors found. Used by GL_CHECK;
 * callable directly too.
 */
int checkError(const char* expr, const char* file, int line) noexcept;

} // namespace gl

/** Runs `expr`; in Debug builds then reports any GL error it raised with the call site. */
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
