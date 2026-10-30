#include "game/track.hpp"

#include <algorithm>

namespace game {

float PlacedChunk::zEnd() const noexcept {
    return zStart + ChunkPrefab::kLength;
}

bool PlacedChunk::contains(float z) const noexcept {
    return z >= zStart && z < zStart + ChunkPrefab::kLength;
}

float PlacedChunk::floorAt(float z) const noexcept {
    if (prefab != nullptr) {
        return prefab->floorAt(z - zEnd()) + baseY;
    }
    return baseY;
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

float Track::floorAt(float z) const noexcept {
    if (const PlacedChunk* chunk = chunkAt(z); chunk != nullptr) {
        return chunk->floorAt(z);
    }
    return 0.0F;
}

int Track::advance(float playerZ, Generator* generator) noexcept {
    int advanceCount = 0;
    while (playerZ < chunks_[headIndex_].zStart - kRecycleMargin) {
        if (generator != nullptr) {
            chunks_[headIndex_].prefab = &generator->nextChunk();
        }
        const PlacedChunk& front = chunks_[(headIndex_ + kChunkCount - 1) % kChunkCount];
        chunks_[headIndex_].zStart = front.zStart - ChunkPrefab::kLength;
        chunks_[headIndex_].baseY = front.baseY + exitOf(front);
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
        chunks_[i].baseY = i == 0 ? 0.0F : chunks_[i - 1].baseY + exitOf(chunks_[i - 1]);
    }
}

float Track::exitOf(const PlacedChunk& chunk) noexcept {
    if (chunk.prefab == nullptr) {
        return 0.0F;
    }
    return chunk.prefab->exitY;
}

} // namespace game
