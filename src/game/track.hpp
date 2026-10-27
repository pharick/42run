#pragma once

#include "game/chunk.hpp"
#include "game/generator.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace game {

struct PlacedChunk {
    float zStart{0.0F};
    const ChunkPrefab* prefab{nullptr};

    [[nodiscard]] float zEnd() const noexcept;
    [[nodiscard]] bool contains(float z) const noexcept;
};

class Track {
public:
    static constexpr std::size_t kChunkCount{9};
    static constexpr float kRecycleMargin{6.0F};

    Track() noexcept;

    void reset() noexcept;
    void reset(Generator& generator) noexcept;

    int update(float playerZ) noexcept;
    int update(float playerZ, Generator& generator) noexcept;

    [[nodiscard]] std::span<const PlacedChunk, kChunkCount> chunks() const noexcept;
    [[nodiscard]] float frontZ() const noexcept;
    [[nodiscard]] float backZ() const noexcept;
    [[nodiscard]] bool covers(float z) const noexcept;
    [[nodiscard]] const PlacedChunk* chunkAt(float z) const noexcept;

private:
    // Recycles the head slot to the front while playerZ is past it.
    // With a generator, each recycled slot gets its next chunk; without one, only the geometry
    // moves.
    int advance(float playerZ, Generator* generator) noexcept;
    // Lays the ring out from z 0 backwards; with a generator every slot also gets its next chunk.
    void refill(Generator* generator) noexcept;

    std::array<PlacedChunk, kChunkCount> chunks_{};
    std::size_t headIndex_{0};
};

} // namespace game
