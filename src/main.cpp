#include "platform/platform.hpp"

#include <GL/glcorearb.h>

#include <iostream>

int main() {
    auto platform = createPlatform();

    bool platformInitialized = platform->init({});

    if (!platformInitialized) {
        std::cerr << "Failed to initialize platform\n";
        return 1;
    }

    std::cout << "Platform initialized successfully\n";

    InputState input{};
    Dimension dimension = platform->framebufferSize();
    std::cout << dimension.width << "x" << dimension.height << "\n";

    auto clearColor =
        reinterpret_cast<PFNGLCLEARCOLORPROC>(platform->glGetProcAddress("glClearColor"));
    auto clear = reinterpret_cast<PFNGLCLEARPROC>(platform->glGetProcAddress("glClear"));

    if (clearColor == nullptr || clear == nullptr) {
        std::cerr << "Failed to load OpenGL functions\n";
        return 1;
    }

    clearColor(0.16F, 0.17F, 0.20F, 1.0F);

    while (!platform->shouldClose()) {
        platform->pollEvents(input);
        if (input.pressed[keyIndex(Key::Escape)]) {
            break;
        }
        clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        platform->swapBuffers();
    }

    return 0;
}
