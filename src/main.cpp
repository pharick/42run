#include "engine/gl/gl.hpp"
#include "engine/shader/shader.hpp"
#include "platform/platform.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <system_error>

namespace {

int run(int argc, char** argv) {
    long maxFrames{-1};
    if (argc >= 3 && std::string_view(argv[1]) == "--frames") {
        std::string_view arg = argv[2];
        const auto [ptr, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), maxFrames);
        if (ec != std::errc{} || ptr != arg.data() + arg.size()) {
            std::cerr << "Invalid --frames argument: " << arg << "\n";
            return 1;
        }
    }

    auto platform = createPlatform();

    const bool platformInitialized = platform->init({});

    if (!platformInitialized) {
        std::cerr << "Failed to initialize platform\n";
        return 1;
    }

    std::cout << "Platform initialized successfully\n";

    const auto missing =
        gl::load([&](const char* name) { return platform->glGetProcAddress(name); });
    if (!missing.empty()) {
        std::cerr << "Failed to load OpenGL functions:\n";
        for (const auto& name : missing) {
            std::cerr << "  " << name << "\n";
        }
        return 1;
    }

    std::cout << "OpenGL functions loaded successfully, GL version: " << gl::GetString(GL_VERSION)
              << "\n";

    InputState input{};
    const Dimension dimension = platform->framebufferSize();
    std::cout << "Framebuffer size: " << dimension.width << "x" << dimension.height << "\n";

    GL_CHECK(gl::ClearColor(0.16F, 0.17F, 0.20F, 1.0F));

    std::filesystem::path root = platform->assetRoot();

#ifdef RUN_DEV_ASSET_DIR
    std::error_code ec;
    if (std::filesystem::is_directory(RUN_DEV_ASSET_DIR, ec)) {
        root = RUN_DEV_ASSET_DIR; // Debug builds: hot reload watches the source tree
    }
#endif

    auto shaderProgram =
        engine::ShaderProgram::load(root / "shaders/triangle.vert", root / "shaders/triangle.frag");

    if (!shaderProgram) {
        std::cerr << "Failed to load shader program\n";
        return 1;
    }

    const std::array<float, 9> vertices = {
        -0.6F, -0.5F, 0.0F, // left
        0.6F,  -0.5F, 0.0F, // right
        0.0F,  0.6F,  0.0F  // top
    };

    GLuint vao{};
    GLuint vbo{};
    GL_CHECK(gl::GenVertexArrays(1, &vao));
    GL_CHECK(gl::BindVertexArray(vao));
    GL_CHECK(gl::GenBuffers(1, &vbo));
    GL_CHECK(gl::BindBuffer(GL_ARRAY_BUFFER, vbo));
    GL_CHECK(gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(vertices)),
                            vertices.data(), GL_STATIC_DRAW));
    GL_CHECK(gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                                     static_cast<GLsizei>(3 * sizeof(float)), nullptr));
    GL_CHECK(gl::EnableVertexAttribArray(0));
    GL_CHECK(gl::BindVertexArray(0));
    GL_CHECK(gl::Enable(GL_DEPTH_TEST));

    long frameCount{0};
    while (!platform->shouldClose() && (maxFrames < 0 || frameCount < maxFrames)) {
        platform->pollEvents(input);
        if (input.pressed[keyIndex(Key::Escape)]) {
            break;
        }

        shaderProgram->reloadIfChanged();

        const Dimension framebufferSize = platform->framebufferSize();
        GL_CHECK(gl::Viewport(0, 0, framebufferSize.width, framebufferSize.height));
        GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

        shaderProgram->use();
        shaderProgram->setVec3("uColor", {.x = 0.95F, .y = 0.55F, .z = 0.15F});
        GL_CHECK(gl::BindVertexArray(vao));
        GL_CHECK(gl::DrawArrays(GL_TRIANGLES, 0, 3));

        platform->swapBuffers();

        ++frameCount;
    }

    GL_CHECK(gl::DeleteBuffers(1, &vbo));
    GL_CHECK(gl::DeleteVertexArrays(1, &vao));

    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "Unhandled exception: " << e.what() << "\n";
        return 1;
    } catch (...) {
        std::cerr << "Unhandled unknown exception\n";
        return 1;
    }
}
