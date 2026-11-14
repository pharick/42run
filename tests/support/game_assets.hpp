// The shipped assets the game library reads, for tests: the kit, the tuning, and a chunk file
// with its placements pointed into a kit. On top of support/assets.hpp, for tests that link game.
// The loaders assert with REQUIRE, so they are called from inside a test case; a helper that runs
// in a static initialiser loads through `assets::kitPath()` and aborts instead.
//
// Usage: `const game::Kit kit = assets::shippedKit();`, then
// `assets::resolvedChunk(assets::chunkPath("straight"), kit)`, or both at once with
// `assets::loadedChunk(fixtures::chunk("cube_wall"))`. A prefab the test loaded itself goes
// through `assets::resolvePlacements(prefab, kit)`.
#pragma once

#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/tuning.hpp"
#include "support/assets.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <filesystem>
#include <optional>
#include <utility>

namespace assets {

/** `assets/kit.txt` loaded. What the loader printed is in the failure's message. */
inline game::Kit shippedKit() {
    game::Kit kit;
    const CaptureStderr capture;
    const bool loaded = kit.load(kitPath());
    INFO(capture.str());
    REQUIRE(loaded);
    return kit;
}

/**
 * `assets/tuning.txt` loaded: what Game::create(assetRoot, seed) reads. The patterns live only
 * there, so a GameTuning{} has none and spawns nothing.
 */
inline game::GameTuning shippedTuning() {
    const CaptureStderr capture;
    const std::optional<game::GameTuning> tuning = game::loadTuning(tuningPath());
    INFO(capture.str());
    REQUIRE(tuning.has_value());
    return tuning.value_or(game::GameTuning{});
}

/**
 * Points every placement's kitAsset of `prefab` into `kit`, the way ChunkLibrary::resolveAssets
 * does it, without the mesh registry. `kit` must outlive the prefab.
 */
inline void resolvePlacements(game::ChunkPrefab& prefab, const game::Kit& kit) {
    for (game::Placement& p : prefab.placements) {
        p.kitAsset = kit.find(p.assetName);
        REQUIRE(p.kitAsset != nullptr);
    }
}

/** The chunk file `file` loaded and resolved against `kit`, which must outlive the prefab. */
inline game::ChunkPrefab resolvedChunk(const std::filesystem::path& file, const game::Kit& kit) {
    const CaptureStderr capture;
    std::optional<game::ChunkPrefab> parsed = game::loadChunk(file);
    INFO(capture.str());
    REQUIRE(parsed.has_value());
    game::ChunkPrefab prefab = std::move(parsed).value_or(game::ChunkPrefab{});
    resolvePlacements(prefab, kit);
    return prefab;
}

/** The shipped kit and one chunk resolved against it. */
struct LoadedChunk {
    game::Kit kit;
    game::ChunkPrefab prefab;
};

/** The shipped kit with the chunk file `file` resolved against it. */
inline LoadedChunk loadedChunk(const std::filesystem::path& file) {
    LoadedChunk out{.kit = shippedKit(), .prefab = {}};
    out.prefab = resolvedChunk(file, out.kit);
    return out;
}

} // namespace assets
