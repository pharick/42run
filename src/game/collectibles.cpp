#include "game/collectibles.hpp"

#include "engine/math/transform.hpp"
#include "game/aabb.hpp"
#include "game/lane_occupancy.hpp"
#include "game/lanes.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace game {

/* CollectibleField */

std::optional<CollectibleField> CollectibleField::create(const Kit& kit, std::uint32_t seed) {
    std::array<AssetId, kCollectibleKindCount> meshes{};
    if (!kit.resolve(kCollectibleAssets, meshes, "collectibles")) {
        return std::nullopt; // resolve printed the reason
    }
    return {CollectibleField(meshes, seed)};
}

void CollectibleField::reset(std::uint32_t seed) noexcept {
    std::ranges::fill(pool_, Collectible{});
    std::ranges::fill(pops_, Pop{});
    score_ = 0;
    clock_ = 0.0F;
    frontier_ = 0.0F;
    popCount_ = 0;
    rng_.seed(seed);
}

void CollectibleField::fill(std::span<const PlacedChunk> slots,
                            const ObstacleField& obstacles) noexcept {
    for (const PlacedChunk& slot : slots) {
        if (slot.zStart >= frontier_ || slot.prefab == nullptr) {
            continue; // already filled, or nothing to fill yet
        }
        const LaneOccupancy occupancy = obstacles.occupancyOf(slot);
        for (int segment = 0; segment < kRowsPerChunk; ++segment) {
            // One chance draw per segment, then one lane draw and one kind draw when it fires:
            // the same seed lays the same rows whatever the chunk.
            if (static_cast<int>(rng_() % 100) >= kRowChance) {
                continue;
            }
            const std::size_t anchor = static_cast<std::size_t>(segment) * kSegmentCells;
            const float zNear = occupancy.zOfCell(anchor);
            std::array<int, kLaneCount> candidates{};
            std::size_t count = 0;
            for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
                bool free = true;
                for (std::size_t i = 0; i < static_cast<std::size_t>(kRowLength); ++i) {
                    free = free && occupancy.at(lane, anchor + i) == CellKind::Free;
                }
                if (free) {
                    candidates[count++] = lane;
                }
            }
            if (count == 0) {
                continue; // every lane has an obstacle here
            }
            const int lane = candidates[rng_() % count];
            spawnRow(slot, lane, zNear, rollKind());
        }
        frontier_ = std::min(frontier_, slot.zStart);
    }
}

void CollectibleField::tick(float deltaTime, float playerZ) noexcept {
    clock_ = math::wrapTau(clock_ + deltaTime);

    // Retire items behind the player; the animation is computed in transformOf.
    for (Collectible& item : pool_) {
        if (item.live && item.position.z > playerZ + Track::kRecycleMargin) {
            item.live = false;
        }
    }

    // Age the pops; a finished one is replaced by the last live one.
    for (std::size_t i = 0; i < popCount_;) {
        pops_[i].age += deltaTime;
        if (pops_[i].age >= kPopDuration) {
            pops_[i] = pops_[--popCount_];
        } else {
            ++i;
        }
    }
}

int CollectibleField::collect(const Aabb& playerBox) noexcept {
    int points = 0;
    for (Collectible& item : pool_) {
        if (!item.live) {
            continue;
        }
        if (!playerBox.overlapsSphere(item.position, kRadius)) {
            continue;
        }
        item.live = false;
        Pop& target = popCount_ < kMaxPops ? pops_[popCount_++]
                                           : *std::ranges::max_element(pops_, {}, &Pop::age);
        target = Pop{
            .position = item.position,
            .mesh = meshes_[static_cast<std::size_t>(item.kind)],
            .age = 0.0F,
        };
        points += kCollectibleValues[static_cast<std::size_t>(item.kind)];
    }
    score_ += points;
    return points;
}

void CollectibleField::rebaseOrigin(float dz) noexcept {
    for (Collectible& item : pool_) {
        item.position.z += dz;
    }
    for (Pop& pop : pops_) {
        pop.position.z += dz;
    }
    frontier_ += dz;
}

std::span<const Collectible> CollectibleField::items() const noexcept {
    return pool_;
}

math::Mat4 CollectibleField::transformOf(const Collectible& item) const noexcept {
    const float hover = std::sin((clock_ * kHoverRate) + item.phase) * kHoverAmplitude;
    const math::Mat4 translation = math::translate(item.position + math::Vec3(0.0F, hover, 0.0F));
    const math::Mat4 rotation = math::rotateY((clock_ * kSpinRate) + item.phase);
    return translation * rotation;
}

void CollectibleField::submitPops(engine::Renderer& renderer, const MeshRegistry& meshes) const {
    for (std::size_t i = 0; i < popCount_; ++i) {
        const Pop& pop = pops_[i];
        const float age = std::clamp(pop.age / kPopDuration, 0.0F, 1.0F);
        const float scale = 1.0F + (age * (kPopScale - 1.0F));
        const math::Mat4 transform =
            math::translate(pop.position) * math::scale(math::Vec3(scale, scale, scale));
        renderer.submitMesh(meshes.mesh(pop.mesh), transform);
    }
}

int CollectibleField::score() const noexcept {
    return score_;
}

[[nodiscard]] std::size_t CollectibleField::liveCount() const noexcept {
    return std::ranges::count_if(pool_, [](const Collectible& c) { return c.live; });
}

[[nodiscard]] std::size_t CollectibleField::popCount() const noexcept {
    return popCount_;
}

[[nodiscard]] AssetId CollectibleField::meshOf(CollectibleKind kind) const noexcept {
    return meshes_[static_cast<std::size_t>(kind)];
}

void CollectibleField::spawnRow(const PlacedChunk& slot, int lane, float zNear,
                                CollectibleKind kind) noexcept {
    for (int i = 0; i < kRowLength; ++i) {
        Collectible* item = takeFree();
        if (item == nullptr) {
            return; // pool full: the rest of the row is dropped
        }
        const float z = zNear - (static_cast<float>(i) * kRowSpacing);
        item->position = math::Vec3(laneX(lane), slot.floorAt(z) + kHeight, z);
        item->kind = kind;
        item->phase = static_cast<float>(i) * kPhaseStep;
        item->live = true;
    }
}

CollectibleKind CollectibleField::rollKind() noexcept {
    constexpr int kTotal =
        std::accumulate(kCollectibleWeights.begin(), kCollectibleWeights.end(), 0);
    int roll = static_cast<int>(rng_() % kTotal);
    for (std::size_t kind = 0; kind < kCollectibleKindCount; ++kind) {
        if (roll < kCollectibleWeights[kind]) {
            return static_cast<CollectibleKind>(kind);
        }
        roll -= kCollectibleWeights[kind];
    }
    return CollectibleKind::Coin; // unreachable: roll < kTotal
}

Collectible* CollectibleField::takeFree() noexcept {
    // A plain loop: std::array's iterator is a class on MSVC's STL, so `auto*` does not bind.
    for (Collectible& item : pool_) {
        if (!item.live) {
            return &item;
        }
    }
    return nullptr;
}

CollectibleField::CollectibleField(std::array<AssetId, kCollectibleKindCount> meshes,
                                   std::uint32_t seed) noexcept
    : meshes_{meshes}, rng_{seed} {}

} // namespace game
