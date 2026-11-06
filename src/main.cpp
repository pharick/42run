#include "app/frame_reporter.hpp"
#include "app/options.hpp"
#include "engine/frame_timer.hpp"
#include "engine/gl/gl.hpp"
#include "engine/renderer.hpp"
#include "game/game.hpp"
#include "platform/platform.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <system_error>

namespace {

int run(int argc, char** argv) {
    const std::span<const char* const> args(argv + 1,
                                            argc > 0 ? static_cast<std::size_t>(argc - 1) : 0);

    const app::OptionsParseResult optionsResult = app::parseArgs(args);
    if (!optionsResult.options) {
        std::cerr << optionsResult.error << "\n" << app::kUsage;
        return 2;
    }
    const app::Options options = *optionsResult.options;
    if (options.help) {
        std::cout << app::kUsage;
        return 0;
    }

    auto platform = platform::createPlatform();
    if (!platform->init({})) {
        return 1; // the backend printed the reason
    }

    const auto missingGLFunctions =
        gl::load([&](const char* name) { return platform->glGetProcAddress(name); });
    if (!missingGLFunctions.empty()) {
        std::cerr << "main: unresolved GL functions:";
        for (const auto& name : missingGLFunctions) {
            std::cerr << ' ' << name;
        }
        std::cerr << "\n";
        return 1;
    }

    std::cout << "42run: OpenGL " << gl::GetString(GL_VERSION) << "\n";

    std::filesystem::path assetRoot = platform->assetRoot();

#ifdef RUN_DEV_ASSET_DIR
    std::error_code ec;
    if (std::filesystem::is_directory(RUN_DEV_ASSET_DIR, ec)) {
        assetRoot = RUN_DEV_ASSET_DIR; // Debug builds: hot reload watches the source tree
    }
#endif

    std::optional<engine::Renderer> renderer = engine::Renderer::create(assetRoot);
    if (!renderer) {
        return 1; // Renderer::create printed the reason
    }

    const std::uint32_t seed = options.seed.value_or(std::random_device{}());
    std::optional<game::Game> game = game::Game::create(assetRoot, seed);
    if (!game) {
        return 1; // Game::create printed the reason
    }

    if (options.ghostMode) {
        game->setGhost(true);
        std::cout << "game: ghost mode, collisions off\n";
    }

    engine::FrameTimer frameTimer(platform->now(), options.maxFrames);
    app::FrameReporter frameReporter(platform->now());
    platform::InputState platformInput{};

    while (!platform->shouldClose() && !frameTimer.frameLimitReached()) {
        const float deltaTime = frameTimer.tick(platform->now());

        platform->pollEvents(platformInput);
        if (platformInput.pressed[keyIndex(platform::Key::Escape)]) {
            break;
        }

        game::Input gameInput{
            .left = platformInput.pressed[keyIndex(platform::Key::Left)],
            .right = platformInput.pressed[keyIndex(platform::Key::Right)],
            .jump = platformInput.pressed[keyIndex(platform::Key::Space)],
            .restart = platformInput.pressed[keyIndex(platform::Key::R)] ||
                       platformInput.pressed[keyIndex(platform::Key::Enter)],
            .toggleDebug = platformInput.pressed[keyIndex(platform::Key::F1)],
        };
        game->update(deltaTime, gameInput);

        const platform::Dimension framebufferSize = platform->framebufferSize();
        renderer->beginFrame(framebufferSize.width, framebufferSize.height, game->camera());
        game->render(*renderer);

        const engine::FrameStats stats = renderer->endFrame();
        if (const std::optional<std::string> reportLine =
                frameReporter.tick(platform->now(), stats)) {
            std::cout << *reportLine << "\n";
        }

        platform->swapBuffers();
    }

    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "main: unhandled exception (" << e.what() << ")\n";
        return 1;
    } catch (...) {
        std::cerr << "main: unhandled exception\n";
        return 1;
    }
}
