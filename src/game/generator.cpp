#include "game/generator.hpp"

#include <algorithm>
#include <iostream>
#include <system_error>
#include <utility>
#include <vector>

namespace game {

/* ChunkLibrary */

bool ChunkLibrary::loadDirectory(const std::filesystem::path& dir) {
    std::error_code ec;
    std::vector<std::filesystem::directory_entry> entries{
        std::filesystem::directory_iterator(dir, ec), {}};
    if (ec) {
        std::cerr << dir.string() << ": failed to read directory (" << ec.message() << ")\n";
        return false;
    }
    int chunksLoaded{0};
    std::ranges::sort(entries, {}, [](const auto& entry) { return entry.path().filename(); });
    const auto pred = [this, &chunksLoaded](const auto& entry) {
        if (!entry.is_regular_file()) {
            return true;
        }
        const auto& path = entry.path();
        if (path.extension() != ".chunk") {
            return true;
        }
        auto result = loadChunk(path);
        if (!result.data) {
            std::cerr << result.error << "\n";
            return false;
        }
        add(std::move(*result.data));
        ++chunksLoaded;
        return true;
    };
    const bool allLoaded = std::ranges::all_of(entries, pred);
    if (allLoaded && chunksLoaded == 0) {
        std::cerr << dir.string() << ": no .chunk files found\n";
        return false;
    }
    return allLoaded;
}

void ChunkLibrary::add(ChunkData chunk) {
    chunks_.push_back(std::move(chunk));
}

int ChunkLibrary::resolveAssets(const Kit& kit) {
    int unresolved{0};
    for (auto& chunk : chunks_) {
        for (auto& placement : chunk.placements) {
            placement.kitAsset = kit.find(placement.assetName);
            if (placement.kitAsset == nullptr) {
                std::cerr << chunk.name << ": unknown asset '" << placement.assetName << "'\n";
                ++unresolved;
            }
        }
    }
    return unresolved;
}

std::span<const ChunkData> ChunkLibrary::chunks() const noexcept {
    return chunks_;
}

const ChunkData* ChunkLibrary::find(std::string_view name) const noexcept {
    for (const auto& chunk : chunks_) {
        if (chunk.name == name) {
            return &chunk;
        }
    }
    return nullptr;
}

std::vector<const ChunkData*> ChunkLibrary::withTag(std::string_view tag) const {
    std::vector<const ChunkData*> result;
    for (const auto& chunk : chunks_) {
        if (chunk.hasTag(tag)) {
            result.push_back(&chunk);
        }
    }
    return result;
}

/* Generator */

Generator::Generator(std::span<const ChunkData* const> pool, std::uint32_t seed,
                     GeneratorRules rules)
    : pool_(pool.begin(), pool.end()), rules_(rules), rng_(seed), seed_(seed) {
    candidates_.reserve(pool_.size());
    reset(seed);
}

void Generator::reset(std::uint32_t seed) {
    rng_.seed(seed);
    seed_ = seed;
    producedChunks_ = 0;
    lastChunk_ = nullptr;
    candidates_.clear();
}

void Generator::setEasyShare(float share) noexcept {
    easyShare_ = std::clamp(share, 0.0F, 1.0F);
}

float Generator::easyShare() const noexcept {
    return easyShare_;
}

const ChunkData& Generator::nextChunk() {
    const bool startPhase = producedChunks_ < rules_.startChunks;
    const bool afterFeature = lastChunk_ != nullptr && lastChunk_->hasTag(rules_.featureTag);

    const bool forceEasy = !startPhase && (easyShare_ > 0.0F) &&
                           (rng_() % 1000) < static_cast<std::uint32_t>(easyShare_ * 1000.0F);
    const bool onlyStart = startPhase || forceEasy;

    candidates_.clear();
    for (const ChunkData* chunk : pool_) {
        if (onlyStart && !chunk->hasTag(rules_.startTag)) {
            continue;
        }

        if (afterFeature && chunk->hasTag(rules_.featureTag)) {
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
    return *lastChunk_;
}

std::uint32_t Generator::seed() const noexcept {
    return seed_;
}

int Generator::producedChunks() const noexcept {
    return producedChunks_;
}

} // namespace game
