// M1.1: gl::load resolves the GL_FUNCTIONS table through a caller-supplied lookup, and
// gl::checkError drains the error queue. No GL context: the lookup is faked.

#include "engine/gl/gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstring>
#include <string>
#include <vector>

namespace {

// Stand-ins with the right shape; never called except fakeGetError.
void dummyGlFunction() {}

std::vector<GLenum> g_errorQueue; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

GLenum APIENTRY fakeGetError() {
    if (g_errorQueue.empty()) {
        return GL_NO_ERROR;
    }
    const GLenum e = g_errorQueue.front();
    g_errorQueue.erase(g_errorQueue.begin());
    return e;
}

// Every name resolves to dummyGlFunction, except glGetError (fakeGetError) and `missingName`.
gl::GetProcFn fakeGetProc(const char* missingName = nullptr) {
    return [missingName](const char* name) -> void* {
        if (missingName != nullptr && std::strcmp(name, missingName) == 0) {
            return nullptr;
        }
        if (std::strcmp(name, "glGetError") == 0) {
            return reinterpret_cast<void*>(&fakeGetError);
        }
        return reinterpret_cast<void*>(&dummyGlFunction);
    };
}

} // namespace

TEST_CASE("gl::load resolves every function in GL_FUNCTIONS", "[engine][gl]") {
    const auto missing = gl::load(fakeGetProc());
    CHECK(missing.empty());
    CHECK(gl::Clear != nullptr);
    CHECK(gl::GetError != nullptr);
    CHECK(gl::UniformMatrix4fv != nullptr);
}

TEST_CASE("gl::load reports exactly the names that resolve to null", "[engine][gl]") {
    const auto missing = gl::load(fakeGetProc("glGenBuffers"));
    REQUIRE(missing.size() == 1);
    CHECK(std::string(missing[0]) == "glGenBuffers");
    CHECK(gl::GenBuffers == nullptr); // a failed lookup leaves a clean nullptr, not a stale pointer
    CHECK(gl::Clear != nullptr);      // the others still loaded
}

TEST_CASE("gl::load asks for the real GL names", "[engine][gl]") {
    std::vector<std::string> asked;
    const auto missing = gl::load([&](const char* name) -> void* {
        asked.emplace_back(name);
        return reinterpret_cast<void*>(&dummyGlFunction);
    });
    CHECK(missing.empty());
    CHECK_FALSE(asked.empty());
    for (const auto& name : asked) {
        INFO("name: " << name);
        CHECK(name.starts_with("gl"));
        CHECK(name.size() > 2);
    }
}

TEST_CASE("gl::checkError drains and counts the queued errors", "[engine][gl]") {
    REQUIRE(gl::load(fakeGetProc()).empty());

    SECTION("no error queued") {
        g_errorQueue.clear();
        CHECK(gl::checkError("expr", "file.cpp", 1) == 0);
    }

    SECTION("several errors are all consumed") {
        g_errorQueue = {GL_INVALID_ENUM, GL_INVALID_OPERATION};
        CHECK(gl::checkError("gl::Something()", "file.cpp", 42) == 2);
        CHECK(g_errorQueue.empty());
        CHECK(gl::checkError("expr", "file.cpp", 43) == 0); // nothing left behind
    }

    SECTION("an unknown enum does not stop the drain") {
        g_errorQueue = {0x9999, GL_OUT_OF_MEMORY};
        CHECK(gl::checkError("expr", "file.cpp", 1) == 2);
    }

    SECTION("without a loaded GetError it reports nothing instead of crashing") {
        REQUIRE_FALSE(gl::load([](const char*) -> void* { return nullptr; }).empty());
        CHECK(gl::GetError == nullptr);
        CHECK(gl::checkError("expr", "file.cpp", 1) == 0);
    }
}
