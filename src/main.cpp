#include "engine/frame_timer.hpp"
#include "engine/gl/gl.hpp"
#include "engine/renderer.hpp"
#include "game/game.hpp"
#include "platform/platform.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <system_error>

namespace {

constexpr float kReportInterval{1.0F}; // seconds
constexpr float kMillisecondsPerSecond{1000.0F};

struct Options {
    int maxFrames{-1};
    std::optional<std::uint32_t> seed;
    bool help{false};
};

constexpr std::string_view kUsage =
    "usage: 42run [--frames N] [--seed N] [--help]\n"
    "  --frames N   render N frames, then exit (smoke tests)\n"
    "  --seed N     chunk generator seed (printed at start; reuse to replay)\n";

template <typename T>
bool parseNumber(std::string_view text, T& out) {
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && ptr == text.data() + text.size();
}

std::optional<Options> parseArgs(std::span<const char* const> args) {
    Options options{};

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == "--frames") {
            if (i + 1 >= args.size()) {
                std::cerr << "main: missing argument for --frames\n";
                return std::nullopt;
            }
            if (!parseNumber(args[i + 1], options.maxFrames)) {
                std::cerr << "main: invalid --frames argument '" << args[i + 1] << "'\n";
                return std::nullopt;
            }
            ++i;
        } else if (arg == "--seed") {
            if (i + 1 >= args.size()) {
                std::cerr << "main: missing argument for --seed\n";
                return std::nullopt;
            }
            if (!parseNumber(args[i + 1], options.seed.emplace())) {
                std::cerr << "main: invalid --seed argument '" << args[i + 1] << "'\n";
                return std::nullopt;
            }
            ++i;
        } else if (arg == "--help") {
            options.help = true;
        } else {
            std::cerr << "main: unrecognized argument '" << arg << "'\n" << kUsage;
            return std::nullopt;
        }
    }

    return options;
}

int run(int argc, char** argv) {
    const std::optional<Options> options =
        parseArgs({argv + 1, static_cast<std::size_t>(argc - 1)});
    if (!options) {
        return 2;
    }
    if (options->help) {
        std::cout << kUsage;
        return 0;
    }

    auto platform = createPlatform();

    if (!platform->init({})) {
        return 1; // the backend printed the reason
    }

    const auto missing =
        gl::load([&](const char* name) { return platform->glGetProcAddress(name); });
    if (!missing.empty()) {
        std::cerr << "main: unresolved GL functions:";
        for (const auto& name : missing) {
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

    const std::uint32_t seed = options->seed.value_or(std::random_device{}());
    std::optional<game::Game> game = game::Game::create(assetRoot, seed);
    if (!game) {
        return 1; // Game::create printed the reason
    }

    engine::FrameTimer frameTimer(platform->now());
    double lastReportTime = platform->now();

    int framesSinceLastReport{0};
    int frameCount{0};

    InputState platformInput{};

    while (!platform->shouldClose() &&
           (options->maxFrames < 0 || frameCount < options->maxFrames)) {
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
            .toggleDebug = platformInput.pressed[keyIndex(Key::F1)],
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
        std::cerr << "main: unhandled exception (" << e.what() << ")\n";
        return 1;
    } catch (...) {
        std::cerr << "main: unhandled exception\n";
        return 1;
    }
}
