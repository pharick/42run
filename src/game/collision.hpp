#pragma once

#include "engine/math/vec.hpp"
#include "game/chunk.hpp"
#include "game/player.hpp"
#include "game/track.hpp"

#include <optional>
#include <span>

namespace game {

struct Aabb {
    math::Vec3 min;
    math::Vec3 max;

    [[nodiscard]] bool overlaps(const Aabb& other) const noexcept;
};

struct Sphere {
    math::Vec3 center;
    float radius{};
};

[[nodiscard]] bool intersects(const Aabb& aabb, const Sphere& sphere) noexcept;
[[nodiscard]] Aabb placementAabb(const Placement& placement, float chunkZEnd) noexcept;

inline constexpr float kPlayerSkin{0.04F};
[[nodiscard]] Aabb playerAabb(const Player& player) noexcept;

struct Hit {
    const PlacedChunk* chunk{};
    const Placement* placement{};
    Aabb box;
};

[[nodiscard]] std::optional<Hit> findHit(const Aabb& playerBox,
                                         std::span<const PlacedChunk* const> chunks) noexcept;

} // namespace game
