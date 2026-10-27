#include "game/track.hpp"

#include <algorithm>

namespace game {

float Chunk::zEnd() const noexcept {
    return zStart + ChunkData::kLength;
}

bool Chunk::contains(float z) const noexcept {
    return z >= zStart && z < zStart + ChunkData::kLength;
}

Track::Track() noexcept {
    reset();
}

void Track::reset() noexcept {
    headIndex_ = 0;
    for (std::size_t i = 0; i < kChunkCount; ++i) {
        chunks_[i].zStart = -(static_cast<float>(i) * ChunkData::kLength);
    }
}

void Track::reset(Generator& generator) noexcept {
    for (std::size_t i = 0; i < kChunkCount; ++i) {
        chunks_[i].data = &generator.nextChunk();
        chunks_[i].zStart = -(static_cast<float>(i) * ChunkData::kLength);
    }
    headIndex_ = 0;
}

int Track::update(float playerZ) noexcept {
    int advanceCount = 0;
    while (playerZ < chunks_[headIndex_].zStart - kRecycleMargin) {
        chunks_[headIndex_].zStart = frontZ() - ChunkData::kLength;
        headIndex_ = (headIndex_ + 1) % kChunkCount;
        ++advanceCount;
    }

    return advanceCount;
}

int Track::update(float playerZ, Generator& generator) noexcept {
    int advanceCount = 0;
    while (playerZ < chunks_[headIndex_].zStart - kRecycleMargin) {
        chunks_[headIndex_].data = &generator.nextChunk();
        chunks_[headIndex_].zStart = frontZ() - ChunkData::kLength;
        headIndex_ = (headIndex_ + 1) % kChunkCount;
        ++advanceCount;
    }

    return advanceCount;
}

std::span<const Chunk, Track::kChunkCount> Track::chunks() const noexcept {
    return {chunks_};
}

float Track::frontZ() const noexcept {
    return chunks_[(headIndex_ + kChunkCount - 1) % kChunkCount].zStart;
}

float Track::backZ() const noexcept {
    return chunks_[headIndex_].zStart;
}

bool Track::covers(float z) const noexcept {
    return std::ranges::any_of(chunks_, [z](const Chunk& c) { return c.contains(z); });
}

const Chunk* Track::chunkAt(float z) const noexcept {
    for (const auto& chunk : chunks_) {
        if (chunk.contains(z)) {
            return &chunk;
        }
    }
    return nullptr;
}

} // namespace game
