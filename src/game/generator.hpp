#pragma once

#include "game/chunk.hpp"

#include <array>
#include <cstdint>
#include <random>
#include <span>
#include <string_view>
#include <vector>

namespace game {

/** What the Generator may pick when. */
struct GeneratorTuning {
    int flatStart{3}; // first picks have exitY == 0 and full light
    std::array<float, 3> lightLevels{1.0F, 0.55F, 0.25F}; // indoor picks
};

/** One slot's worth of generator output. */
struct ChunkPick {
    const ChunkPrefab* prefab{nullptr}; // into the pool; lives as long as the library
    float lightLevel{1.0F};             // 1 full sun; scales the lit term
};

/**
 * Picks the next chunk from a pool with a seeded std::mt19937, so a seed replays a run. The first
 * flatStart picks are flat chunks (exitY == 0), and a featureTag chunk never follows another.
 * Never allocates after construction.
 */
class Generator {
public:
    static constexpr std::string_view kFeatureTag{"feature"}; // never two in a row
    static constexpr std::string_view kOutdoorTag{"outdoor"}; // always full light

    /**
     * `pool` must be non-empty and its prefabs must outlive the generator; the pointers are copied.
     */
    Generator(std::span<const ChunkPrefab* const> pool, std::uint32_t seed,
              GeneratorTuning tuning = {});

    /** Tuning for every pick from now on; the pick history is kept. */
    void setTuning(const GeneratorTuning& tuning) noexcept;

    /** Reseeds and forgets the pick history, as if freshly constructed. */
    void reset(std::uint32_t seed);
    /** The next pick; its prefab is in the pool and lives as long as the library. */
    [[nodiscard]] ChunkPick nextChunk();
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int producedChunks() const noexcept;

private:
    /** The level for `prefab` under the rules; always consumes one RNG draw. */
    float nextLightLevel(const ChunkPrefab& prefab);

    std::vector<const ChunkPrefab*> pool_;
    std::vector<const ChunkPrefab*> candidates_;
    GeneratorTuning tuning_;
    std::mt19937 rng_;
    std::uint32_t seed_{0};
    const ChunkPrefab* lastChunk_{nullptr};
    int producedChunks_{0};
};

} // namespace game
