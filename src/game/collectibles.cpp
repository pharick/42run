#include "game/collectibles.hpp"

#include "game/collision.hpp"
#include "game/player.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

constexpr float kTau{2.0F * math::kPi};

} // namespace

namespace game {

/* LaneOccupancy */

LaneOccupancy LaneOccupancy::of(const PlacedChunk& slot) noexcept {
    constexpr auto kLength = static_cast<float>(kMeters);
    if (!slot.prefab) {
        return {};
    }
    const float zEnd = slot.zEnd();
    LaneOccupancy occupancy;
    occupancy.zEnd_ = zEnd;
    for (const auto& placement : slot.prefab->placements) {
        if (placement.kitAsset == nullptr || placement.kitAsset->collider != ColliderKind::Box) {
            continue;
        }
        const Aabb box = placementAabb(placement, zEnd, slot.baseY);
        const float floor = slot.floorAt(0.5F * (box.min.z + box.max.z));
        if (box.min.y >= floor + Player::kSize.y || box.max.y <= floor + 0.05F) {
            continue;
        }
        const float dNear = std::clamp(zEnd - box.max.z, 0.0F, kLength);
        const float dFar = std::clamp(zEnd - box.min.z, 0.0F, kLength);
        if (dFar <= 0.0F || dNear >= kLength) {
            continue;
        }
        const auto from = static_cast<std::size_t>(std::floor(dNear));
        const auto to = static_cast<std::size_t>(std::ceil(dFar));
        for (std::size_t metre = from; metre < to; ++metre) {
            for (std::size_t laneIndex = 0; laneIndex < 3; ++laneIndex) {
                const float laneX = 2.0F * (static_cast<float>(laneIndex) - 1.0F);
                if (box.min.x < laneX + kBandHalfWidth && box.max.x > laneX - kBandHalfWidth) {
                    occupancy.cells_[laneIndex][metre] = true;
                }
            }
        }
    }

    return occupancy;
}

bool LaneOccupancy::blocked(int lane, float zFar, float zNear) const noexcept {
    constexpr auto kLength = static_cast<float>(kMeters);
    if (lane < -1 || lane > 1) {
        return true; // out of bounds lanes are always blocked
    }
    const float dFrom = std::clamp(zEnd_ - zNear, 0.0F, kLength);
    const float dTo = std::clamp(zEnd_ - zFar, 0.0F, kLength);
    if (dFrom >= dTo) {
        return false;
    }
    const auto from = static_cast<std::size_t>(std::floor(dFrom));
    const auto to = static_cast<std::size_t>(std::ceil(dTo));
    for (std::size_t metre = from; metre < to; ++metre) {
        if (cells_[lane + 1][metre]) {
            return true;
        }
    }
    return false;
}

bool LaneOccupancy::freeLane(int lane) const noexcept {
    if (lane < -1 || lane > 1) {
        return false;
    }
    for (std::size_t metre = 0; metre < kMeters; ++metre) {
        if (cells_[lane + 1][metre]) {
            return false;
        }
    }
    return true;
}

/* CollectibleField */

// NOLINTNEXTLINE(bugprone-random-generator-seed): reset(seed) seeds rng_ before any draw
CollectibleField::CollectibleField(std::array<MeshId, kCollectibleKindCount> meshes) noexcept
    : meshes_(meshes) {}

void CollectibleField::reset(std::uint32_t seed) noexcept {
    std::ranges::fill(pool_, Collectible{});
    std::ranges::fill(pops_, Pop{});
    score_ = 0;
    clock_ = 0.0F;
    frontier_ = 0.0F;
    popCount_ = 0;
    rng_.seed(seed);
}

void CollectibleField::fill(std::span<const PlacedChunk> slots) noexcept {
    // A row spans kRowLength items from zNear toward -z; the half metre on each side keeps a
    // pickup's sphere out of the face of a box.
    constexpr float kRowSpan = (static_cast<float>(kRowLength - 1) * kRowSpacing) + 1.0F;

    for (const PlacedChunk& slot : slots) {
        if (slot.zStart >= frontier_ || slot.prefab == nullptr) {
            continue; // already filled, or nothing to fill yet
        }
        const LaneOccupancy occupancy = LaneOccupancy::of(slot);
        for (int segment = 0; segment < kRowsPerChunk; ++segment) {
            // One chance draw per segment, then one lane draw and one kind draw when it fires:
            // the same seed lays the same rows whatever the chunk.
            if (static_cast<int>(rng_() % 100) >= kRowChance) {
                continue;
            }
            const float zNear = slot.zEnd() - (kSegmentLength * static_cast<float>(segment)) - 0.5F;
            std::array<int, 3> candidates{};
            std::size_t count = 0;
            for (int lane = -1; lane <= 1; ++lane) {
                if (!occupancy.blocked(lane, zNear - kRowSpan, zNear + 0.5F)) {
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
    clock_ = std::fmod(clock_ + deltaTime, kTau);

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
        const auto sphere = Sphere{.center = item.position, .radius = kRadius};
        if (!intersects(playerBox, sphere)) {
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

[[nodiscard]] MeshId CollectibleField::meshOf(CollectibleKind kind) const noexcept {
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
        item->position = math::Vec3(2.0F * static_cast<float>(lane), slot.floorAt(z) + kHeight, z);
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

} // namespace game
