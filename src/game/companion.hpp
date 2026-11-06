#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/kit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game {

/** The cat body's two sockets, model space, m; read from kit.txt attach lines. */
struct CatSkeleton {
    math::Vec3 neck;
    math::Vec3 tail;

    /**
     * Reads cat_body's neck and tail sockets.
     * Prints the reason and returns nullopt if one is missing.
     */
    [[nodiscard]] static std::optional<CatSkeleton> fromKit(const Kit& kit);
};

/**
 * The cat beside the runner: chases the player's lane with a short lag, bobs with the distance
 * run, wags its tail on a clock. Cosmetic: no collider, never jumps.
 */
class CompanionRig {
public:
    /** A rig part; also the index into pose() and Game's part mesh table. */
    enum class Part : std::uint8_t {
        Body,
        Head,
        Tail,
    };

    static constexpr std::size_t kPartCount{3};
    static constexpr float kOffsetX{-0.65F};                 // m; left of player's x
    static constexpr float kOffsetZ{0.3F};                   // m; behind player's feet (+z)
    static constexpr float kLaneLag{0.08F};                  // s, time constant toward the target x
    static constexpr float kStrideLength{0.8F};              // m per bob cycle
    static constexpr float kBob{0.02F};                      // m, upward only
    static constexpr float kHeadNod{math::radians(8.0F)};    // radians, amplitude about x
    static constexpr float kTailSwing{math::radians(35.0F)}; // radians, amplitude about z
    static constexpr float kTailRate{8.0F};                  // radians/s, wag clock

    /**
     * Reads the cat_body sockets from `kit`. Prints the reason and returns nullopt when a socket is
     * missing.
     */
    [[nodiscard]] static std::optional<CompanionRig> create(const Kit& kit);
    /** The part meshes, indexed by Part. */
    [[nodiscard]] const std::array<AssetId, kPartCount>& meshes() const noexcept;

    /**
     * Eases x toward `playerX + kOffsetX` over `deltaTime` seconds, advances the bob by
     * `distanceDelta` m and the tail clock by `deltaTime`.
     */
    void update(float deltaTime, float distanceDelta, float playerX) noexcept;
    /** Snaps x to `playerX + kOffsetX`; phase 0, tail centred. */
    void reset(float playerX) noexcept;

    /**
     * Model matrices for the three parts, indexed by Part, with the cat standing at x() on the
     * floor `floorY` at `z` (world, m; the caller passes playerZ + kOffsetZ and the floor there),
     * facing -z. Never allocates.
     */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(float floorY, float z) const noexcept;
    /** The cat's current x, m (lags the player's). */
    [[nodiscard]] float x() const noexcept;
    /** Bob phase, radians in [0, 2π). */
    [[nodiscard]] float phase() const noexcept;
    /** Tail clock, radians in [0, 2π). */
    [[nodiscard]] float tailPhase() const noexcept;

private:
    CompanionRig(const CatSkeleton& skeleton,
                 const std::array<AssetId, kPartCount>& meshes) noexcept;

    CatSkeleton skeleton_;
    float x_{kOffsetX};     // m, world
    float phase_{0.0F};     // radians in [0, 2π)
    float tailPhase_{0.0F}; // radians in [0, 2π)
    std::array<AssetId, kPartCount> meshes_{};
};

} // namespace game
