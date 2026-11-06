#pragma once

#include "engine/math/vec.hpp"

namespace game {

/** An axis-aligned box in world space, m. */
struct Aabb {
    math::Vec3 min;
    math::Vec3 max;

    /** Strict overlap: touching faces do not count. */
    [[nodiscard]] bool overlaps(const Aabb& other) const noexcept;
    /**
     * True when the sphere at `center` with `radius` (m) reaches the box;
     * touching does not count.
     */
    [[nodiscard]] bool overlapsSphere(math::Vec3 center, float radius) const noexcept;
};

} // namespace game
