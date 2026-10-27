#include "game/track.hpp"

#include <algorithm>

namespace game {

float PlacedChunk::zEnd() const noexcept {
    return zStart + ChunkPrefab::kLength;
}

bool PlacedChunk::contains(float z) const noexcept {
    return z >= zStart && z < zStart + ChunkPrefab::kLength;
}

Track::Track() noexcept {
    reset();
}

void Track::reset() noexcept {
    refill(nullptr);
}

void Track::reset(Generator& generator) noexcept {
    refill(&generator);
}

int Track::update(float playerZ) noexcept {
    return advance(playerZ, nullptr);
}

int Track::update(float playerZ, Generator& generator) noexcept {
    return advance(playerZ, &generator);
}

std::span<const PlacedChunk, Track::kChunkCount> Track::chunks() const noexcept {
    return {chunks_};
}

float Track::frontZ() const noexcept {
    return chunks_[(headIndex_ + kChunkCount - 1) % kChunkCount].zStart;
}

float Track::backZ() const noexcept {
    return chunks_[headIndex_].zStart;
}

bool Track::covers(float z) const noexcept {
    return std::ranges::any_of(chunks_, [z](const PlacedChunk& c) { return c.contains(z); });
}

const PlacedChunk* Track::chunkAt(float z) const noexcept {
    for (const auto& chunk : chunks_) {
        if (chunk.contains(z)) {
            return &chunk;
        }
    }
    return nullptr;
}

int Track::advance(float playerZ, Generator* generator) noexcept {
    int advanceCount = 0;
    while (playerZ < chunks_[headIndex_].zStart - kRecycleMargin) {
        if (generator != nullptr) {
            chunks_[headIndex_].prefab = &generator->nextChunk();
        }
        chunks_[headIndex_].zStart = frontZ() - ChunkPrefab::kLength;
        headIndex_ = (headIndex_ + 1) % kChunkCount;
        ++advanceCount;
    }

    return advanceCount;
}

void Track::refill(Generator* generator) noexcept {
    headIndex_ = 0;
    for (std::size_t i = 0; i < kChunkCount; ++i) {
        if (generator != nullptr) {
            chunks_[i].prefab = &generator->nextChunk();
        }
        chunks_[i].zStart = -(static_cast<float>(i) * ChunkPrefab::kLength);
    }
}

} // namespace game
