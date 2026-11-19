#include "app/best_distance.hpp"
#include "app/frame_reporter.hpp"
#include "app/options.hpp"
#include "engine/gl/gl.hpp"
#include "engine/io/file_watch.hpp"
#include "engine/render/renderer.hpp"
#include "engine/time/fixed_step.hpp"
#include "engine/time/frame_timer.hpp"
#include "game/game.hpp"
#include "game/view/game_view.hpp"
#include "platform/fs/fs.hpp"
#include "platform/platform.hpp"

#include <cmath>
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

static_assert(app::kMaxBestDistance == game::Game::kMaxMeters, "best.txt holds any best");

/**
 * One frame of game input from the platform's keys and mouse. A key fills every set it has a
 * meaning in (Escape is pause and resume, Space is jump, confirm and the wireframe toggle); the
 * game reads the set its state wants. The arrows add orbit at Inspector::kKeySpeed over
 * `deltaTime` seconds, a left-button drag at kMouseSpeed per point, and each wheel notch zooms
 * by kZoomPerNotch.
 */
game::Input mapInput(const platform::InputState& in, float deltaTime) {
    using platform::Key;
    const auto pressed = [&](Key key) { return in.pressed[platform::keyIndex(key)]; };
    const auto axis = [&](Key positive, Key negative) {
        return static_cast<float>(in.down[platform::keyIndex(positive)]) -
               static_cast<float>(in.down[platform::keyIndex(negative)]);
    };
    const float keyStep = game::Inspector::kKeySpeed * deltaTime;
    const float drag = in.mouse.leftButtonDown ? game::Inspector::kMouseSpeed : 0.0F;
    return game::Input{
        .menu =
            {
                .confirm = pressed(Key::Space),
                .back = pressed(Key::Q),
                .resume = pressed(Key::Escape),
            },
        .play =
            {
                .left = pressed(Key::Left),
                .right = pressed(Key::Right),
                .jump = pressed(Key::Space),
                .pause = pressed(Key::Escape),
            },
        .inspect =
            {
                .nextSlot = pressed(Key::Enter),
                .toggleWireframe = pressed(Key::Space),
                .orbitYaw = (axis(Key::Right, Key::Left) * keyStep) + (in.mouse.dx * drag),
                .orbitPitch = (axis(Key::Down, Key::Up) * keyStep) + (in.mouse.dy * drag),
                .zoom = std::pow(game::Inspector::kZoomPerNotch, in.mouse.scroll),
            },
        .toggleInspect = pressed(Key::F1),
    };
}

/** Reloads `watch`'s file into `game` when it changed and prints the reload line. */
void reloadTuningIfChanged(engine::FileWatch& watch, game::Game& game) {
    if (watch.changed()) {
        const std::optional<game::GameTuning> loadedTuning = game::loadTuning(watch.path());
        if (!loadedTuning) {
            return; // loadTuning printed the reason
        }
        game.applyTuning(*loadedTuning);
        std::cout << "main: tuning reloaded from " << watch.path().string() << "\n";
    }
}

/**
 * Where the best distance is kept: best.txt next to the executable. Empty when the executable's
 * path is unknown; the game then runs without a stored best.
 */
std::filesystem::path bestDistancePath() {
    // TODO(M5.1): inside the bundle on macOS; move to Application Support with the packaging.
    const std::string executable = platform::fs::executablePath();
    if (executable.empty()) {
        return {}; // executablePath printed the reason
    }
    return std::filesystem::path(executable).parent_path() / "best.txt";
}

/** Writes the game's best distance to `path` once it has grown past `saved`, and updates `saved`.
 */
void saveBestIfGrown(const std::filesystem::path& path, const game::Game& game, int& saved) {
    if (game.bestDistance() <= saved) {
        return;
    }
    saved = game.bestDistance(); // also after a failed write: one diagnostic, not one per frame
    if (!path.empty()) {
        (void)app::saveBestDistance(path, saved); // it printed the reason
    }
}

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

    std::cout << "main: OpenGL " << gl::GetString(GL_VERSION) << "\n";

    std::filesystem::path assetRoot = platform::fs::assetRoot();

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

    const std::filesystem::path tuningPath = options.tuningFile.value_or(assetRoot / "tuning.txt");
    const std::optional<game::GameTuning> gameTuning = game::loadTuning(tuningPath);
    if (!gameTuning) {
        return 1; // loadTuning printed the reason
    }
    if (options.tuningFile) {
        std::cout << "main: tuning loaded from " << tuningPath.string() << "\n";
    }

    const std::uint32_t seed = options.seed.value_or(std::random_device{}());

    std::optional<game::Game> game = game::Game::create(assetRoot, seed, *gameTuning);
    if (!game) {
        return 1; // Game::create printed the reason
    }

    // The view's meshes are indexed by the game's kit, so it is made from that kit.
    const std::optional<game::GameView> view = game::GameView::create(assetRoot, game->kit());
    if (!view) {
        return 1; // GameView::create printed the reason
    }

    if (options.ghostMode) {
        game->setGhost(true);
        std::cout << "game: ghost mode, collisions off\n";
    }

    const std::filesystem::path bestPath = bestDistancePath();
    int savedBest = bestPath.empty() ? 0 : app::loadBestDistance(bestPath);
    game->setBestDistance(savedBest);

    engine::FrameTimer frameTimer(platform->now(), options.maxFrames);
    app::FrameReporter frameReporter(platform->now());
    platform::InputState platformInput{};
    engine::FixedStep fixedStep;
    engine::FileWatch tuningWatch(tuningPath); // the asset file or --tuning: a save reloads either
    game::Input pendingInput{};

    // Q on a screen ends the loop through the game; the close button through the platform.
    while (!platform->shouldClose() && !frameTimer.frameLimitReached() && !game->quitRequested()) {
        const float deltaTime = frameTimer.tick(platform->now());
        reloadTuningIfChanged(tuningWatch, *game);

        platform->pollEvents(platformInput);

        pendingInput = game::mergeInput(pendingInput, mapInput(platformInput, deltaTime));

        for (int steps = fixedStep.consume(deltaTime); steps > 0; --steps) {
            game->update(fixedStep.stepSeconds(), pendingInput);
            pendingInput = game::Input{};
        }
        saveBestIfGrown(bestPath, *game, savedBest);

        const platform::Dimension framebufferSize = platform->framebufferSize();
        renderer->beginFrame(framebufferSize.width, framebufferSize.height,
                             game->camera(fixedStep.alpha()));
        view->render(*game, *renderer, fixedStep.alpha());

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
