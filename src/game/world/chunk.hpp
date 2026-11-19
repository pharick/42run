#pragma once

#include "engine/math/vec.hpp"
#include "game/world/kit.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/** One asset placed in a chunk, as a `place` line in the .chunk file describes it. */
struct Placement {
    std::string assetName;
    math::Vec3 position;               // chunk-local, m; z in [-ChunkPrefab::kLength, 0]
    float rotY{0.0F};                  // degrees about y
    float scale{1.0F};                 // uniform, > 0
    const KitAsset* kitAsset{nullptr}; // borrowed from the Kit; null until resolveAssets
};

/**
 * A chunk template parsed from a .chunk file: kLength metres of track with its placements. The
 * Track points at these; the ChunkLibrary owns them.
 */
struct ChunkPrefab {
    static constexpr float kLength{12.0F}; // m along -z

    std::string name;              // file stem
    std::vector<std::string> tags; // at least one; world/tags.hpp names those the game reads
    float exitY{0.0F};             // m; the next chunk's floor relative to this one's entry
    float rampZ{0.0F};             // m; chunk-local z where the floor starts changing toward exitY
    float rampLength{0.0F};        // m along -z; 0: a step at the exit
    float ceilingY{3.0F};          // m
    float daylightFactor{0.0F};    // inside light over outside light, 0 closed to 1 open sky
    std::vector<Placement> placements; // at least one

    [[nodiscard]] bool hasTag(std::string_view tag) const;
    /** Floor height at chunk-local z: 0 before rampZ, exitY past the ramp, linear between. */
    [[nodiscard]] float floorAt(float z) const noexcept;
};

/**
 * Owns every ChunkPrefab. Pointers from find() and withTag() stay valid until the next add(); the
 * Generator and Track hold such pointers, so load everything first. Move-only: a move keeps the
 * prefabs where those pointers point, and a copy would not.
 */
class ChunkLibrary {
public:
    /**
     * Loads every .chunk file in `dir` in filename order; prints the reason and returns nullopt
     * when the directory cannot be read, a file is bad, or it holds no .chunk file.
     */
    [[nodiscard]] static std::optional<ChunkLibrary>
    loadDirectory(const std::filesystem::path& dir);

    ChunkLibrary() = default; // empty: add() fills it

    ChunkLibrary(const ChunkLibrary&) = delete;
    ChunkLibrary(ChunkLibrary&&) noexcept = default;

    ChunkLibrary& operator=(const ChunkLibrary&) = delete;
    ChunkLibrary& operator=(ChunkLibrary&&) noexcept = default;

    ~ChunkLibrary() = default;

    void add(ChunkPrefab chunk);
    /**
     * Points every placement at its KitAsset, then checks that no chunk tagged kKitTag has a
     * box collider standing in a lane. Prints each unknown asset and each such chunk, and
     * returns how many it printed.
     */
    int resolveAssets(const Kit& kit);

    [[nodiscard]] std::span<const ChunkPrefab> chunks() const noexcept;
    /** The prefab called `name`, or null. */
    [[nodiscard]] const ChunkPrefab* find(std::string_view name) const noexcept;
    /** Every prefab carrying `tag`, in library order. Allocates. */
    [[nodiscard]] std::vector<const ChunkPrefab*> withTag(std::string_view tag) const;

private:
    std::vector<ChunkPrefab> chunks_;
};

/**
 * Parses .chunk text: `tag <word>`, `exitY <n>`, `ramp <z> <length>`, `daylightFactor <n>`,
 * `ceilingY <n>`, `place <asset> <x> <y> <z> <rotY> <scale>`, `#` comments. Needs at least one tag
 * and one placement. `name` labels the diagnostic and becomes the prefab name. Prints the reason
 * and returns nullopt on error.
 */
[[nodiscard]] std::optional<ChunkPrefab> parseChunk(std::string_view data, std::string_view name);
/**
 * readTextFile + parseChunk; the prefab is named after the file stem.
 * Prints the reason and returns nullopt on error.
 */
[[nodiscard]] std::optional<ChunkPrefab> loadChunk(const std::filesystem::path& path);

} // namespace game
