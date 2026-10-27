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

class ChunkLibrary {
public:
    [[nodiscard]] bool loadDirectory(const std::filesystem::path& dir);
    void add(ChunkPrefab chunk);
    int resolveAssets(const Kit& kit);

    [[nodiscard]] std::span<const ChunkPrefab> chunks() const noexcept;
    [[nodiscard]] const ChunkPrefab* find(std::string_view name) const noexcept;
    [[nodiscard]] std::vector<const ChunkPrefab*> withTag(std::string_view tag) const;

private:
    std::vector<ChunkPrefab> chunks_;
};

struct GeneratorRules {
    int startChunks{2};
    std::string_view startTag{"start"};
    std::string_view featureTag{"feature"};
};

class Generator {
public:
    // pool must be a non-empty span of pointers to chunks, and the chunks must remain valid for the
    // lifetime of the generator
    Generator(std::span<const ChunkPrefab* const> pool, std::uint32_t seed,
              GeneratorRules rules = {});

    void reset(std::uint32_t seed);
    void setEasyShare(float share) noexcept;

    [[nodiscard]] float easyShare() const noexcept;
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
