#pragma once

#include "game/chunk.hpp"
#include "game/generator.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace game {

struct Chunk {
    float zStart{0.0F};
    const ChunkData* data{nullptr};

    [[nodiscard]] float zEnd() const noexcept;
    [[nodiscard]] bool contains(float z) const noexcept;
};

class Track {
public:
    static constexpr float kChunkLength{12.0F};
    static constexpr std::size_t kChunkCount{9};
    static constexpr float kRecycleMargin{6.0F};

    Track() noexcept;

    void reset() noexcept;
    void reset(Generator& generator) noexcept;

    int update(float playerZ) noexcept;
    int update(float playerZ, Generator& generator) noexcept;

    [[nodiscard]] std::span<const Chunk, kChunkCount> chunks() const noexcept;
    [[nodiscard]] float frontZ() const noexcept;
    [[nodiscard]] float backZ() const noexcept;
    [[nodiscard]] bool covers(float z) const noexcept;
    [[nodiscard]] const Chunk* chunkAt(float z) const noexcept;

private:
    std::array<Chunk, kChunkCount> chunks_{};
    std::size_t headIndex_{0};
};

} // namespace game
