#pragma once

#include "game/chunk.hpp"

#include <cstdint>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace game {

/** What the Generator may pick when. */
struct GeneratorRules {
    int flatStart{3};                       // first picks have exitY == 0
    std::string_view featureTag{"feature"}; // never two in a row
};

/**
 * Picks the next chunk from a pool with a seeded std::mt19937, so a seed replays a run. The first
 * flatStart picks are flat chunks (exitY == 0), and a featureTag chunk never follows another.
 * Never allocates after construction.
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
    /** The next pick; the reference is into the pool and lives as long as the library. */
    [[nodiscard]] const ChunkPrefab& nextChunk();
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int producedChunks() const noexcept;

private:
    std::vector<const ChunkPrefab*> pool_;
    std::vector<const ChunkPrefab*> candidates_;
    GeneratorRules rules_;
    std::mt19937 rng_;
    std::uint32_t seed_{0};
    const ChunkPrefab* lastChunk_{nullptr};
    int producedChunks_{0};
};

} // namespace game
