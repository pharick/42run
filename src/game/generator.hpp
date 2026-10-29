#pragma once

#include "game/chunk.hpp"
#include "game/kit.hpp"

#include <cstdint>
#include <filesystem>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace game {

/* ChunkLibrary */

/**
 * Owns every ChunkPrefab. Pointers from find() and withTag() stay valid until the next add(); the
 * Generator and Track hold such pointers, so load everything first.
 */
class ChunkLibrary {
public:
    /**
     * Loads every .chunk file in `dir` in filename order;
     * prints the reason and returns false on failure.
     */
    [[nodiscard]] bool loadDirectory(const std::filesystem::path& dir);
    void add(ChunkPrefab chunk);
    /**
     * Points every placement at its KitAsset and MeshId;
     * prints each unknown asset and returns the count.
     */
    int resolveAssets(const Kit& kit, const MeshRegistry& meshRegistry);

    [[nodiscard]] std::span<const ChunkPrefab> chunks() const noexcept;
    /** The prefab called `name`, or null. */
    [[nodiscard]] const ChunkPrefab* find(std::string_view name) const noexcept;
    /** Every prefab carrying `tag`, in library order. Allocates. */
    [[nodiscard]] std::vector<const ChunkPrefab*> withTag(std::string_view tag) const;

private:
    std::vector<ChunkPrefab> chunks_;
};

/* GeneratorRules */

/** What the Generator may pick when. */
struct GeneratorRules {
    int startChunks{2};                     // the first picks carry startTag
    std::string_view startTag{"start"};     // obstacle-free chunks
    std::string_view featureTag{"feature"}; // never two in a row
};

/* Generator */

/**
 * Picks the next chunk from a pool with a seeded std::mt19937, so a seed replays a run. Rules: the
 * first startChunks picks and an easyShare of the rest come from startTag chunks, and a featureTag
 * chunk never follows another. Never allocates after construction.
 */
class Generator {
public:
    /**
     * `pool` must be non-empty and its prefabs must outlive the generator; the pointers are copied.
     */
    Generator(std::span<const ChunkPrefab* const> pool, std::uint32_t seed,
              GeneratorRules rules = {});

    /** Reseeds and forgets the pick history, as if freshly constructed. */
    void reset(std::uint32_t seed);
    /**
     * Probability (clamped to 0..1) that a pick after the start phase is forced to a startTag
     * chunk.
     */
    void setEasyShare(float share) noexcept;

    [[nodiscard]] float easyShare() const noexcept;
    /** The next pick; the reference is into the pool and lives as long as the library. */
    [[nodiscard]] const ChunkPrefab& nextChunk();
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int producedChunks() const noexcept;

private:
    std::vector<const ChunkPrefab*> pool_;
    std::vector<const ChunkPrefab*> candidates_;
    GeneratorRules rules_;
    float easyShare_{0.0F};
    std::mt19937 rng_;
    std::uint32_t seed_{0};
    const ChunkPrefab* lastChunk_{nullptr};
    int producedChunks_{0};
};

} // namespace game
