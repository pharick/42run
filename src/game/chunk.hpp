#pragma once

#include "engine/math/vec.hpp"
#include "game/mesh_registry.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game {

struct KitAsset;

/** One asset placed in a chunk, as a `place` line in the .chunk file describes it. */
struct Placement {
    std::string assetName;
    math::Vec3 position;               // chunk-local, m; z in [-ChunkPrefab::kLength, 0]
    float rotY{0.0F};                  // degrees about y
    float scale{1.0F};                 // uniform, > 0
    const KitAsset* kitAsset{nullptr}; // borrowed from the Kit; null until resolveAssets
    std::optional<MeshId> meshId;      // set with kitAsset by resolveAssets
};

/**
 * A chunk template parsed from a .chunk file: kLength metres of track with its placements. The
 * Track points at these; the ChunkLibrary owns them.
 */
struct ChunkPrefab {
    static constexpr float kLength{12.0F}; // m along -z

    std::string name;              // file stem
    std::vector<std::string> tags; // at least one; "start", "feature", "kit" drive the Generator
    float exitY{0.0F};             // m; the next chunk's floor relative to this one's entry
    float rampZ{0.0F};             // m; chunk-local z where the floor starts changing toward exitY
    float rampLength{0.0F};        // m along -z; 0: a step at the exit
    float ceilingY{3.0F};          // m
    std::vector<Placement> placements; // at least one

    [[nodiscard]] bool hasTag(std::string_view tag) const;
    /** Floor height at chunk-local z: 0 before rampZ, exitY past the ramp, linear between. */
    [[nodiscard]] float floorAt(float z) const noexcept;
};

/** Either the prefab or the diagnostic, never both; `error` is a complete compiler-style line. */
struct ChunkParseResult {
    std::optional<ChunkPrefab> prefab;
    std::string error;
};

/**
 * Parses .chunk text: `tag <word>`, `exitY <n>`, `ceilingY <n>`, `place <asset> <x> <y> <z> <rotY>
 * <scale>`, `#` comments. Needs at least one tag and one placement. `name` labels the diagnostic
 * and becomes the prefab name. Never prints.
 */
[[nodiscard]] ChunkParseResult parseChunk(std::string_view data, std::string_view name);
/** readTextFile + parseChunk; the prefab is named after the file stem. Never prints. */
[[nodiscard]] ChunkParseResult loadChunk(const std::filesystem::path& path);

} // namespace game
