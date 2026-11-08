#include "game/generator.hpp"

#include <vector>

namespace game {

/* Generator */

Generator::Generator(std::span<const ChunkPrefab* const> pool, std::uint32_t seed,
                     GeneratorTuning tuning)
    : pool_(pool.begin(), pool.end()), tuning_{tuning}, rng_{seed}, seed_{seed} {
    candidates_.reserve(pool_.size());
    reset(seed);
}

void Generator::setTuning(const GeneratorTuning& tuning) noexcept {
    tuning_ = tuning;
}

void Generator::reset(std::uint32_t seed) {
    rng_.seed(seed);
    seed_ = seed;
    producedChunks_ = 0;
    lastChunk_ = nullptr;
    candidates_.clear();
}

ChunkPick Generator::nextChunk() {
    const bool afterFeature = lastChunk_ != nullptr && lastChunk_->hasTag(kFeatureTag);

    candidates_.clear();
    for (const ChunkPrefab* chunk : pool_) {
        if (afterFeature && chunk->hasTag(kFeatureTag)) {
            continue;
        }
        if (producedChunks_ < tuning_.flatStart && chunk->exitY != 0.0F) {
            continue;
        }
        candidates_.push_back(chunk);
    }
    if (candidates_.empty()) {
        candidates_.assign(pool_.begin(), pool_.end());
    }

    const auto index = rng_() % candidates_.size();
    lastChunk_ = candidates_[index];
    ++producedChunks_;
    return {
        .prefab = lastChunk_,
        .lightLevel = nextLightLevel(*lastChunk_),
    };
}

std::uint32_t Generator::seed() const noexcept {
    return seed_;
}

int Generator::producedChunks() const noexcept {
    return producedChunks_;
}

float Generator::nextLightLevel(const ChunkPrefab& prefab) {
    const auto draw = rng_(); // every pick consumes one draw, so a seed replays the same track
    if (prefab.hasTag(kOutdoorTag) || producedChunks_ <= tuning_.flatStart) {
        return 1.0F;
    }
    return tuning_.lightLevels[draw % tuning_.lightLevels.size()];
}

} // namespace game
