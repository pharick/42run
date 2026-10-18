#include "engine/gl/gl.hpp"
#include "platform/platform.hpp"

#include <iostream>

int main() {
    auto platform = createPlatform();

    bool platformInitialized = platform->init({});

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
    Dimension dimension = platform->framebufferSize();
    std::cout << "Framebuffer size: " << dimension.width << "x" << dimension.height << "\n";

    gl::ClearColor(0.16F, 0.17F, 0.20F, 1.0F);

    while (!platform->shouldClose()) {
        platform->pollEvents(input);
        if (input.pressed[keyIndex(Key::Escape)]) {
            break;
        }
        GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
        platform->swapBuffers();
    }

    return 0;
}
