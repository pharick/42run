#include "engine/camera/camera.hpp"
#include "engine/gl/gl.hpp"
#include "engine/mesh/mesh.hpp"
#include "engine/mesh/obj.hpp"
#include "engine/renderer/renderer.hpp"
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

constexpr float kRadiansPerPoint{0.005F};
constexpr float kRotationSpeed{0.5F}; // radians per second
constexpr int kDeskColumns{20};
constexpr int kDeskRows{10};
constexpr float kDeskSpacing{2.5F};
constexpr float kReportInterval{1.0F}; // seconds
constexpr float kMillisecondsPerSecond{1000.0F};
constexpr float kXCentering{(kDeskColumns - 1) * 0.5F};
constexpr float kZCentering{(kDeskRows - 1) * 0.5F};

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

    std::filesystem::path assetRoot = platform->assetRoot();

#ifdef RUN_DEV_ASSET_DIR
    std::error_code ec;
    if (std::filesystem::is_directory(RUN_DEV_ASSET_DIR, ec)) {
        assetRoot = RUN_DEV_ASSET_DIR; // Debug builds: hot reload watches the source tree
    }
#endif

    std::optional<engine::Renderer> renderer = engine::Renderer::create(assetRoot);
    if (!renderer) {
        std::cerr << "Failed to create renderer\n";
        return 1;
    }

    engine::OrbitCamera orbitCamera{.distance = 35.0F};

    const auto meshData = engine::loadObj(assetRoot / "models/desk.obj");
    if (!meshData) {
        std::cerr << "Failed to load mesh data\n";
        return 1;
    }
    const engine::Mesh mesh(*meshData);

    const std::chrono::time_point startTime = std::chrono::steady_clock::now();
    std::chrono::time_point lastReportTime = startTime;
    int framesSinceLastReport{0};
    int frameCount{0};
    InputState input{};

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

        const float seconds =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime).count();
        const engine::Camera camera = orbitCamera.camera();
        const Dimension framebufferSize = platform->framebufferSize();

        renderer->beginFrame(framebufferSize.width, framebufferSize.height, camera);

        for (int i = 0; i < kDeskRows * kDeskColumns; ++i) {
            const int row = i / kDeskColumns;
            const int col = i % kDeskColumns;
            const math::Mat4 modelMatrix =
                math::translate({
                    .x = (static_cast<float>(col) - kXCentering) * kDeskSpacing,
                    .y = 0.0F,
                    .z = (static_cast<float>(row) - kZCentering) * kDeskSpacing,
                }) *
                math::rotateY(seconds * kRotationSpeed);
            renderer->submitMesh(mesh, modelMatrix);
        }

        const engine::FrameStats stats = renderer->endFrame();

        platform->swapBuffers();

        ++frameCount;
        ++framesSinceLastReport;

        const std::chrono::time_point now = std::chrono::steady_clock::now();
        const float secondsSinceLastReport =
            std::chrono::duration<float>(now - lastReportTime).count();
        if (secondsSinceLastReport >= kReportInterval) {
            const float frameMs = kMillisecondsPerSecond * secondsSinceLastReport /
                                  static_cast<float>(framesSinceLastReport);
            std::cout << frameMs << " ms/frame ("
                      << static_cast<float>(framesSinceLastReport) / secondsSinceLastReport
                      << " fps), submitted " << stats.submitted << ", draws " << stats.drawCalls
                      << ", vao binds " << stats.vaoBinds << "\n";
            lastReportTime = now;
            framesSinceLastReport = 0;
        }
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
