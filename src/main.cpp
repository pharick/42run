#include "engine/frame_timer/frame_timer.hpp"
#include "engine/gl/gl.hpp"
#include "engine/renderer/renderer.hpp"
#include "game/game.hpp"
#include "platform/platform.hpp"

#include <charconv>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>
#include <system_error>

namespace {

constexpr float kReportInterval{1.0F}; // seconds
constexpr float kMillisecondsPerSecond{1000.0F};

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

    std::optional<game::Game> game = game::Game::create(assetRoot);
    if (!game) {
        std::cerr << "Failed to create game\n";
        return 1;
    }

    engine::FrameTimer frameTimer(platform->now());
    double lastReportTime = platform->now();

    int framesSinceLastReport{0};
    int frameCount{0};

    InputState platformInput{};

    while (!platform->shouldClose() && (maxFrames < 0 || frameCount < maxFrames)) {
        const float deltaTime = frameTimer.tick(platform->now());

        platform->pollEvents(platformInput);
        if (platformInput.pressed[keyIndex(Key::Escape)]) {
            break;
        }

        game::Input gameInput{
            .left = platformInput.pressed[keyIndex(Key::Left)],
            .right = platformInput.pressed[keyIndex(Key::Right)],
            .jump = platformInput.pressed[keyIndex(Key::Space)],
            .restart = platformInput.pressed[keyIndex(Key::R)] ||
                       platformInput.pressed[keyIndex(Key::Enter)],
        };
        game->update(deltaTime, gameInput);

        const Dimension framebufferSize = platform->framebufferSize();
        renderer->beginFrame(framebufferSize.width, framebufferSize.height, game->camera());
        game->render(*renderer);
        const engine::FrameStats stats = renderer->endFrame();

        platform->swapBuffers();

        ++frameCount;
        ++framesSinceLastReport;

        const double now = platform->now();
        const auto secondsSinceLastReport = static_cast<float>(now - lastReportTime);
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
