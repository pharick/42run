#include "engine/camera/camera.hpp"
#include "engine/gl/gl.hpp"
#include "engine/lighting/lighting.hpp"
#include "engine/mesh/mesh.hpp"
#include "engine/mesh/obj.hpp"
#include "engine/shader/shader.hpp"
#include "engine/texture/texture.hpp"
#include "platform/platform.hpp"

#include <charconv>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <system_error>

namespace {

constexpr float kRadiansPerPoint = 0.005F;
constexpr float kRotationSpeed = 0.5F; // radians per second

int run(int argc, char** argv) {
    int maxFrames{-1};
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
        engine::ShaderProgram::load(root / "shaders/mesh.vert", root / "shaders/mesh.frag");

    if (!shaderProgram) {
        std::cerr << "Failed to load shader program\n";
        return 1;
    }

    engine::OrbitCamera orbitCamera;

    const auto meshData = engine::loadObj(root / "models/spirit_house.obj");
    if (!meshData) {
        std::cerr << "Failed to load mesh data\n";
        return 1;
    }
    const engine::Mesh mesh(*meshData);

    const auto paletteImage = engine::loadBmp(root / "images/palette.bmp");
    if (!paletteImage) {
        std::cerr << "Failed to load palette image\n";
        return 1;
    }
    const engine::Texture paletteTexture(*paletteImage);
    paletteTexture.bind(0);

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    const std::chrono::time_point startTime = std::chrono::steady_clock::now();
    int frameCount{0};

    while (!platform->shouldClose() && (maxFrames < 0 || frameCount < maxFrames)) {
        platform->pollEvents(input);
        if (input.pressed[keyIndex(Key::Escape)]) {
            break;
        }
        if (input.mouse.leftButtonDown) {
            orbitCamera.rotate(-input.mouse.dx * kRadiansPerPoint,
                               input.mouse.dy * kRadiansPerPoint);
        }
        if (input.mouse.scroll != 0.0F) {
            orbitCamera.zoom(std::pow(0.9F, input.mouse.scroll));
        }

        shaderProgram->reloadIfChanged();

        const Dimension framebufferSize = platform->framebufferSize();
        GL_CHECK(gl::Viewport(0, 0, framebufferSize.width, framebufferSize.height));
        GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

        const engine::Camera camera = orbitCamera.camera();

        const float aspectRatio =
            static_cast<float>(framebufferSize.width) / static_cast<float>(framebufferSize.height);
        const math::Mat4 viewProjectionMatrix = camera.viewProjection(aspectRatio);

        const float seconds =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();
        const math::Mat4 modelMatrix = math::rotateY(seconds * kRotationSpeed);

        const math::Mat4 normalMatrix = math::normalMatrix(modelMatrix);

        shaderProgram->use();
        shaderProgram->setInt("uPalette", 0);
        shaderProgram->setMat4("uModelMatrix", modelMatrix);
        shaderProgram->setMat4("uViewProjectionMatrix", viewProjectionMatrix);
        shaderProgram->setMat4("uNormalMatrix", normalMatrix);
        shaderProgram->setVec3("uLightDirection", engine::kDefaultLight.direction);

        mesh.draw();

        platform->swapBuffers();

        ++frameCount;
    }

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
