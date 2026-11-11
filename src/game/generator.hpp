#pragma once

#include "game/chunk.hpp"

#include <cstdint>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace game {

/** What the Generator may pick when. */
struct GeneratorTuning {
    int flatStart{3}; // first picks are flat chunks tagged start: open sky
};

/**
 * Picks the next chunk from a pool with a seeded std::mt19937, so a seed replays a run. The first
 * flatStart picks are flat chunks (exitY == 0) having the start tag, and a featureTag chunk never
 * follows another. Never allocates after construction.
 */
class Generator {
public:
    static constexpr std::string_view kStartTag{"start"};     // may open a run
    static constexpr std::string_view kFeatureTag{"feature"}; // never two in a row
    static constexpr std::string_view kOutdoorTag{"outdoor"}; // outdoor obstacle kinds

    /**
     * `pool` must be non-empty and its prefabs must outlive the generator; the pointers are copied.
     */
    Generator(std::span<const ChunkPrefab* const> pool, std::uint32_t seed,
              GeneratorTuning tuning = {});

    /** Tuning for every pick from now on; the pick history is kept. */
    void setTuning(const GeneratorTuning& tuning) noexcept;

    /** Reseeds and forgets the pick history, as if freshly constructed. */
    void reset(std::uint32_t seed);
    /** The next pick; in the pool, lives as long as the library. Never null. */
    [[nodiscard]] const ChunkPrefab* nextChunk();
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int producedChunks() const noexcept;

private:
    std::vector<const ChunkPrefab*> pool_;
    std::vector<const ChunkPrefab*> candidates_;
    GeneratorTuning tuning_;
    std::mt19937 rng_;
    std::uint32_t seed_{0};
    const ChunkPrefab* lastChunk_{nullptr};
    int producedChunks_{0};
};

} // namespace game
