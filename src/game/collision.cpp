#include "game/collision.hpp"

#include "engine/math/transform.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

bool Aabb::overlaps(const Aabb& other) const noexcept {
    return min.x < other.max.x && max.x > other.min.x && min.y < other.max.y &&
           max.y > other.min.y && min.z < other.max.z && max.z > other.min.z;
}

bool intersects(const Aabb& aabb, const Sphere& sphere) noexcept {
    const auto closestPoint = math::Vec3(std::clamp(sphere.center.x, aabb.min.x, aabb.max.x),
                                         std::clamp(sphere.center.y, aabb.min.y, aabb.max.y),
                                         std::clamp(sphere.center.z, aabb.min.z, aabb.max.z));
    const auto distanceSquared = math::lengthSquared(closestPoint - sphere.center);
    return distanceSquared < (sphere.radius * sphere.radius);
}

Aabb placementAabb(const Placement& placement, float chunkZEnd, float chunkBaseY) noexcept {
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
    const math::Vec3 world(placement.position.x, chunkBaseY + placement.position.y,
                           chunkZEnd + placement.position.z);
    return Aabb{.min = world + math::Vec3(minX, lo.y, minZ),
                .max = world + math::Vec3(maxX, hi.y, maxZ)};
}

Aabb playerAabb(const Player& player) noexcept {
    const float halfWidth = Player::kSize.x / 2.0F;
    const float halfDepth = Player::kSize.z / 2.0F;
    return Aabb{
        .min = math::Vec3(player.position().x - halfWidth + kPlayerSkin,
                          player.position().y + kPlayerSkin,
                          player.position().z - halfDepth + kPlayerSkin),
        .max = math::Vec3(player.position().x + halfWidth - kPlayerSkin,
                          player.position().y + Player::kSize.y - kPlayerSkin,
                          player.position().z + halfDepth - kPlayerSkin),
    };
}

std::optional<Hit> findHit(const Aabb& playerBox,
                           std::span<const PlacedChunk* const> chunks) noexcept {
    for (const auto* chunk : chunks) {
        if (!chunk || !chunk->prefab) {
            continue;
        }
        for (const auto& placement : chunk->prefab->placements) {
            if (!placement.kitAsset || placement.kitAsset->collider != ColliderKind::Box) {
                continue;
            }
            const auto placementBox = placementAabb(placement, chunk->zEnd(), chunk->baseY);
            if (playerBox.overlaps(placementBox)) {
                return Hit{
                    .chunk = chunk,
                    .placement = &placement,
                    .box = placementBox,
                };
            }
        }
    }
    return std::nullopt;
}

} // namespace game
