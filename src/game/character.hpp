#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/kit.hpp"
#include "game/player.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game {

/** The torso's five sockets, model space, m; read from kit.txt attach lines. */
struct Skeleton {
    math::Vec3 neck;
    math::Vec3 shoulderLeft;
    math::Vec3 shoulderRight;
    math::Vec3 hipLeft;
    math::Vec3 hipRight;

    /**
     * Reads char_torso's neck, shoulder_l/r and hip_l/r sockets; nullopt if one is missing. Never
     * prints.
     */
    [[nodiscard]] static std::optional<Skeleton> fromKit(const Kit& kit);
};

/** The six-part runner: a distance-driven walk cycle and a jump pose, posed around a feet point. */
class CharacterRig {
public:
    /** A rig part; also the index into pose() and Game's part mesh table. */
    enum class Part : std::uint8_t {
        Torso,
        Head,
        ArmLeft,
        ArmRight,
        LegLeft,
        LegRight,
    };

    static constexpr std::size_t kPartCount{6};
    static constexpr float kRootHeight{0.8F};               // m, hips above the feet
    static constexpr float kStrideLength{1.6F};             // m per full cycle
    static constexpr float kLegSwing{math::radians(35.0F)}; // radians, amplitude
    static constexpr float kArmSwing{math::radians(30.0F)}; // radians, amplitude
    static constexpr float kBob{0.03F};                     // m, upward only
    static constexpr float kPoseBlend{15.0F};               // 1/s, run <-> jump pose

    explicit CharacterRig(const Skeleton& skeleton) noexcept;

    /**
     * Advances the cycle by `distanceDelta` m when grounded and blends toward the jump pose when
     * airborne; `deltaTime` in seconds drives only the blend.
     */
    void update(float deltaTime, float distanceDelta, PlayerState state) noexcept;
    /** Returns to phase 0 and the run pose. */
    void reset() noexcept;

    /**
     * Model matrices for the six parts, indexed by Part, with the feet at `feet` (world, m),
     * facing -z; never allocates.
     */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(math::Vec3 feet) const noexcept;
    /** Returns the current phase of the walk cycle, in radians. */
    [[nodiscard]] float phase() const noexcept;
    /** Returns the weight of the jump pose, in [0, 1]. */
    [[nodiscard]] float jumpWeight() const noexcept;

private:
    Skeleton skeleton_;
    float phase_{0.0F};      // radians in [0, 2π)
    float jumpWeight_{0.0F}; // 0 run, 1 jump pose
};

} // namespace game
