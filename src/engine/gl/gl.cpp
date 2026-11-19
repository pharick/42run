#include "engine/gl/gl.hpp"

#include <iostream>
#include <vector>

namespace gl {

namespace {

const char* errorName(GLenum err) noexcept {
    switch (err) {
    case GL_INVALID_ENUM:
        return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:
        return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION:
        return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION:
        return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY:
        return "GL_OUT_OF_MEMORY";
    default:
        return "GL_<unknown>";
    }
}

} // namespace

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): defined here, set once by load()
#define GL_DEFINE(name, type) type name = nullptr;
GL_FUNCTIONS(GL_DEFINE)
#undef GL_DEFINE
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

std::vector<const char*> load(const GetProcFn& getProc) {
    std::vector<const char*> missing;

#define GL_LOAD(name, type)                                                                        \
    name = reinterpret_cast<type>(getProc("gl" #name));                                            \
    if ((name) == nullptr) {                                                                       \
        missing.push_back("gl" #name);                                                             \
    }
    GL_FUNCTIONS(GL_LOAD)
#undef GL_LOAD

    return missing;
}

int checkError(const char* expr, const char* file, int line) noexcept {
    if (GetError == nullptr) { // loader not run (or failed): nothing to ask
        return 0;
    }
    int count = 0;
    for (GLenum err = GetError(); err != GL_NO_ERROR && count < kMaxErrorsPerCheck;
         err = GetError()) {
        std::cerr << file << ':' << line << ": " << expr << ": " << errorName(err) << '\n';
        ++count;
    }
    return count;
}

} // namespace gl
