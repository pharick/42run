#include "game/track.hpp"

#include <algorithm>

namespace game {

float Chunk::zEnd() const noexcept {
    return zStart + Track::kChunkLength;
}

bool Chunk::contains(float z) const noexcept {
    return z >= zStart && z < zStart + Track::kChunkLength;
}

Track::Track() noexcept {
    reset();
}

void Track::reset() noexcept {
    headIndex_ = 0;
    for (std::size_t i = 0; i < kChunkCount; ++i) {
        chunks_[i].zStart = -(static_cast<float>(i) * kChunkLength);
    }
}

int Track::update(float playerZ) noexcept {
    int advanceCount = 0;
    while (playerZ < chunks_[headIndex_].zStart - kRecycleMargin) {
        chunks_[headIndex_].zStart = frontZ() - kChunkLength;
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

} // namespace game
