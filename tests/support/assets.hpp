// The shipped assets, for tests: where the files are, and the renderer and the interface font
// built from them. A test that includes this is marked ASSETS in tests/CMakeLists.txt and links
// platform, which finds the assets/ copy next to the binaries. The kit, the tuning and the chunks
// need the game library: they are in support/game_assets.hpp.
//
// Usage: `engine::Renderer renderer = assets::makeRenderer();` after a fake GL is installed,
// `const engine::Font font = assets::shippedFont();`, `game::Kit::load(assets::kitPath())`.
#pragma once

#include "engine/render/font.hpp"
#include "engine/render/renderer.hpp"
#include "platform/fs/fs.hpp"

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace assets {

/** The asset root: the assets/ copy next to the test binaries. */
inline std::filesystem::path root() {
    return std::filesystem::path{platform::fs::assetRoot()};
}

/** `assets/kit.txt`. */
inline std::filesystem::path kitPath() {
    return root() / "kit.txt";
}

/** `assets/tuning.txt`. */
inline std::filesystem::path tuningPath() {
    return root() / "tuning.txt";
}

/** `assets/fonts/ui.txt`. */
inline std::filesystem::path fontPath() {
    return root() / "fonts/ui.txt";
}

/** `assets/chunks/<name>.chunk`. */
inline std::filesystem::path chunkPath(std::string_view name) {
    return root() / "chunks" / (std::string(name) + ".chunk");
}

/**
 * A renderer over the shipped shaders, palette and font atlas. Needs a fake GL installed. Aborts
 * when it does not load: the type is move-only, so there is no value_or, and an abort keeps the
 * optional's access checked for clang-tidy.
 */
inline engine::Renderer makeRenderer() {
    std::optional<engine::Renderer> renderer = engine::Renderer::create(root());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

/** `assets/fonts/ui.txt` loaded, as tools/fontgen.py wrote it. Aborts when it does not load. */
inline engine::Font shippedFont() {
    std::optional<engine::Font> font = engine::Font::load(fontPath());
    if (!font) {
        std::abort();
    }
    return *font;
}

} // namespace assets
