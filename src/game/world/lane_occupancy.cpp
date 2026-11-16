#include "game/world/lane_occupancy.hpp"

#include "engine/math/transform.hpp"
#include "game/world/aabb.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

namespace {

/**
 * The world-space box of a placed asset: kit bounds scaled about the model origin, turned about
 * y (exact for multiples of 90 degrees, conservative otherwise) and moved to `chunkZEnd` + the
 * chunk-local position. `placement.kitAsset` must be resolved.
 */
Aabb placementAabb(const Placement& placement) noexcept {
    const KitAsset& asset = *placement.kitAsset;

    // 1. Scale about the pivot (the model origin), so a box grows up from its base.
    const math::Vec3 lo = asset.boundsMin * placement.scale;
    const math::Vec3 hi = asset.boundsMax * placement.scale;

    // 2. Rotate the four xz corners about Y and enclose them. Exact for multiples of 90 degrees,
    //    conservative otherwise. Same convention as math::rotateY: x' = x c + z s, z' = -x s + z c.
    const float angle = math::radians(placement.rotY);
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    float minX = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float minZ = minX;
    float maxZ = maxX;
    for (const float x : {lo.x, hi.x}) {
        for (const float z : {lo.z, hi.z}) {
            const float rx = (x * c) + (z * s);
            const float rz = (-x * s) + (z * c);
            minX = std::min(minX, rx);
            maxX = std::max(maxX, rx);
            minZ = std::min(minZ, rz);
            maxZ = std::max(maxZ, rz);
        }
    }

    // 3. Translate into the world: the chunk's entry edge plus the chunk-local position.
    const math::Vec3 world(placement.position.x, placement.position.y, placement.position.z);
    return Aabb{.min = world + math::Vec3(minX, lo.y, minZ),
                .max = world + math::Vec3(maxX, hi.y, maxZ)};
}

} // namespace

LaneOccupancy::LaneOccupancy(float zEnd) noexcept : zEnd_{zEnd} {}

LaneOccupancy LaneOccupancy::of(const ChunkPrefab& prefab) noexcept {
    LaneOccupancy occupancy;
    for (const auto& placement : prefab.placements) {
        if (placement.kitAsset == nullptr || placement.kitAsset->collider != ColliderKind::Box) {
            continue;
        }
        const Aabb box = placementAabb(placement);
        const float floor = prefab.floorAt(0.5F * (box.min.z + box.max.z));
        if (box.max.y <= floor + 0.05F) {
            continue; // level with the floor: a slab, not an obstacle
        }
        const float dNear = std::clamp(-box.max.z, 0.0F, ChunkPrefab::kLength);
        const float dFar = std::clamp(-box.min.z, 0.0F, ChunkPrefab::kLength);
        if (dFar <= 0.0F || dNear >= ChunkPrefab::kLength) {
            continue;
        }
        const auto from = static_cast<std::size_t>(std::floor(dNear));
        const auto to = static_cast<std::size_t>(std::ceil(dFar));
        for (std::size_t metre = from; metre < to; ++metre) {
            for (int lane = kMinLane; lane <= kMaxLane; ++lane) {
                if (box.min.x < laneX(lane) + kBandHalfWidth &&
                    box.max.x > laneX(lane) - kBandHalfWidth) {
                    occupancy.mark(lane, metre, CellKind::Dodge);
                }
            }
        }
    }
    return occupancy;
}

void LaneOccupancy::mark(int lane, std::size_t metre, CellKind kind) noexcept {
    if (!isLane(lane) || metre >= kMeters) {
        return;
    }
    CellKind& cell = cells_[laneIndex(lane)][metre];
    cell = std::max(cell, kind);
}

CellKind LaneOccupancy::at(int lane, std::size_t metre) const noexcept {
    if (!isLane(lane) || metre >= kMeters) {
        return CellKind::Dodge; // out-of-range reads as Dodge
    }
    return cells_[laneIndex(lane)][metre];
}

bool LaneOccupancy::allFree() const noexcept {
    for (const auto& lane : cells_) {
        for (CellKind cell : lane) {
            if (cell != CellKind::Free) {
                return false;
            }
        }
    }
    return true;
}

float LaneOccupancy::zOfCell(std::size_t metre) const noexcept {
    return zEnd_ - static_cast<float>(metre) - 0.5F;
}

float LaneOccupancy::zEnd() const noexcept {
    return zEnd_;
}

} // namespace game
