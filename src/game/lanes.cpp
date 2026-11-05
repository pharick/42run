#include "game/lanes.hpp"

#include "game/collision.hpp"
#include "game/player.hpp"

#include <algorithm>
#include <cmath>

namespace game {

LaneOccupancy::LaneOccupancy(float zEnd) noexcept : zEnd_{zEnd} {}

LaneOccupancy LaneOccupancy::of(const PlacedChunk& slot) noexcept {
    if (slot.prefab == nullptr) {
        return {};
    }
    LaneOccupancy occupancy{slot.zEnd()};
    for (const auto& placement : slot.prefab->placements) {
        if (placement.kitAsset == nullptr || placement.kitAsset->collider != ColliderKind::Box) {
            continue;
        }
        const Aabb box = placementAabb(placement, slot.zEnd(), slot.baseY);
        const float floor = slot.floorAt(0.5F * (box.min.z + box.max.z));
        if (box.min.y >= floor + Player::kSize.y || box.max.y <= floor + 0.05F) {
            continue;
        }
        const float dNear = std::clamp(slot.zEnd() - box.max.z, 0.0F, ChunkPrefab::kLength);
        const float dFar = std::clamp(slot.zEnd() - box.min.z, 0.0F, ChunkPrefab::kLength);
        if (dFar <= 0.0F || dNear >= ChunkPrefab::kLength) {
            continue;
        }
        const auto from = static_cast<std::size_t>(std::floor(dNear));
        const auto to = static_cast<std::size_t>(std::ceil(dFar));
        for (std::size_t metre = from; metre < to; ++metre) {
            for (int lane = -1; lane <= 1; ++lane) {
                const float laneX = 2.0F * static_cast<float>(lane);
                if (box.min.x < laneX + kBandHalfWidth && box.max.x > laneX - kBandHalfWidth) {
                    occupancy.mark(lane, metre, CellKind::Dodge);
                }
            }
        }
    }
    return occupancy;
}

void LaneOccupancy::mark(int lane, std::size_t metre, CellKind kind) noexcept {
    if (lane < -1 || lane > 1 || metre >= kMeters) {
        return;
    }
    CellKind& cell = cells_[lane + 1][metre];
    cell = std::max(cell, kind);
}

CellKind LaneOccupancy::at(int lane, std::size_t metre) const noexcept {
    if (lane < -1 || lane > 1 || metre >= kMeters) {
        return CellKind::Dodge; // out-of-range reads as Dodge
    }
    return cells_[lane + 1][metre];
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
