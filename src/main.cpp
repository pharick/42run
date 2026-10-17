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

    InputState input{};
    Dimension dimension = platform->framebufferSize();
    std::cout << dimension.width << "x" << dimension.height << "\n";
    while (!platform->shouldClose()) {
        platform->pollEvents(input);
        if (input.pressed[keyIndex(Key::Escape)]) {
            break;
        }
        platform->swapBuffers();
    }

    return 0;
}
