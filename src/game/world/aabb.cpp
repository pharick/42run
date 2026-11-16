#include "game/world/aabb.hpp"

#include <algorithm>

namespace game {

bool Aabb::overlaps(const Aabb& other) const noexcept {
    return min.x < other.max.x && max.x > other.min.x && min.y < other.max.y &&
           max.y > other.min.y && min.z < other.max.z && max.z > other.min.z;
}

bool Aabb::overlapsSphere(math::Vec3 center, float radius) const noexcept {
    const auto closestPoint =
        math::Vec3(std::clamp(center.x, min.x, max.x), std::clamp(center.y, min.y, max.y),
                   std::clamp(center.z, min.z, max.z));
    const auto distanceSquared = math::lengthSquared(closestPoint - center);
    return distanceSquared < (radius * radius);
}

} // namespace game
