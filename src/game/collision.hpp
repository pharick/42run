#pragma once

#include "engine/math/vec.hpp"
#include "game/chunk.hpp"
#include "game/player.hpp"
#include "game/track.hpp"

#include <optional>
#include <span>

namespace game {

/** An axis-aligned box in world space, m. */
struct Aabb {
    math::Vec3 min;
    math::Vec3 max;

    /** Strict overlap: touching faces do not count. */
    [[nodiscard]] bool overlaps(const Aabb& other) const noexcept;
};

/** A sphere in world space, m. */
struct Sphere {
    math::Vec3 center;
    float radius{};
};

/** Strict test: the sphere's centre is closer than `radius` to the box. */
[[nodiscard]] bool intersects(const Aabb& aabb, const Sphere& sphere) noexcept;
/**
 * The world-space box of a placed asset: kit bounds scaled about the model origin, rotated about
 * y (exact for multiples of 90 degrees, conservative otherwise) and moved to `chunkZEnd` + the
 * chunk-local position. `placement.kitAsset` must be resolved.
 */
[[nodiscard]] Aabb placementAabb(const Placement& placement, float chunkZEnd,
                                 float chunkBaseY) noexcept;

inline constexpr float kPlayerSkin{0.04F}; // m shaved off each side of the player box
/** The player's box: Player::kSize centred on x and z, standing on y, shrunk by kPlayerSkin. */
[[nodiscard]] Aabb playerAabb(const Player& player) noexcept;

/** A collision: both pointers are non-null and borrowed from the Track and its prefab. */
struct Hit {
    const PlacedChunk* chunk{};
    const Placement* placement{};
    Aabb box; // the placement's world-space box
};

/**
 * The first box-collider placement whose box overlaps `playerBox`, scanning `chunks` in order;
 * null chunks and unresolved placements are skipped. Never allocates.
 */
[[nodiscard]] std::optional<Hit> findHit(const Aabb& playerBox,
                                         std::span<const PlacedChunk* const> chunks) noexcept;

} // namespace game
