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

/**
 * The runner's ten sockets, each in its parent's model space, m; read from kit.txt attach lines.
 */
struct CharacterSkeleton {
    math::Vec3 waist;         // on the pelvis
    math::Vec3 hipLeft;       // on the pelvis
    math::Vec3 hipRight;      // on the pelvis
    math::Vec3 neck;          // on the chest
    math::Vec3 shoulderLeft;  // on the chest
    math::Vec3 shoulderRight; // on the chest
    math::Vec3 elbow;         // on the upper arm
    math::Vec3 wrist;         // on the forearm
    math::Vec3 knee;          // on the thigh
    math::Vec3 ankle;         // on the shin

    /**
     * Reads the sockets of runner_pelvis, runner_chest, runner_upper_arm, runner_forearm,
     * runner_thigh and runner_shin. Prints which one is missing and returns nullopt.
     */
    [[nodiscard]] static std::optional<CharacterSkeleton> fromKit(const Kit& kit);
};

/** One side's joint angles, radians about x unless noted; all zero hangs straight down. */
struct SidePose {
    float upperArm{0.0F};  // positive swings back
    float armSpread{0.0F}; // about z, positive away from the body
    float elbow{0.0F};     // negative bends
    float thigh{0.0F};     // positive swings back
    float knee{0.0F};      // positive bends
    float foot{0.0F};      // positive points the toe down
};

/** A whole-body pose as joint angles, radians; all zero stands straight with the soles at y = 0. */
struct CharacterPose {
    float lift{0.0F};   // m, hips above kRootHeight
    float pelvis{0.0F}; // positive leans forward
    float chest{0.0F};  // positive leans forward
    float twist{0.0F};  // about y, the chest against the pelvis
    float head{0.0F};   // positive nods down
    SidePose left;
    SidePose right;
};

/** Returns `a` at t = 0 and `b` at t = 1, every field blended linearly. */
[[nodiscard]] CharacterPose lerp(const CharacterPose& a, const CharacterPose& b, float t) noexcept;

/**
 * The fifteen-part runner: a distance-driven walk cycle and a jump pose,
 * posed around a feet point.
 */
class CharacterRig {
public:
    /** A rig part; also the index into pose() and Game's part mesh table. */
    enum class Part : std::uint8_t {
        Pelvis,
        Chest,
        Head,
        UpperArmLeft,
        ForearmLeft,
        HandLeft,
        UpperArmRight,
        ForearmRight,
        HandRight,
        ThighLeft,
        ShinLeft,
        FootLeft,
        ThighRight,
        ShinRight,
        FootRight,
    };

    static constexpr std::size_t kPartCount{15};
    static constexpr float kRootHeight{0.8F};               // m, hips above the feet
    static constexpr float kStrideLength{1.6F};             // m per full cycle
    static constexpr float kLegSwing{math::radians(35.0F)}; // radians, amplitude
    static constexpr float kArmSwing{math::radians(30.0F)}; // radians, amplitude
    static constexpr float kBob{0.03F};                     // m, upward only
    static constexpr float kPoseBlend{15.0F};               // 1/s, run <-> jump pose

    /**
     * Reads the torso sockets and the six part assets from `kit`. Prints the reason and returns
     * nullopt when a socket or an asset is missing.
     */
    [[nodiscard]] static std::optional<CharacterRig> create(const Kit& kit);
    /** The part meshes, indexed by Part. */
    [[nodiscard]] const std::array<AssetId, kPartCount>& meshes() const noexcept;
    /**
     * The joint angles of this frame: the run cycle blended toward the jump pose by jumpWeight().
     */
    [[nodiscard]] CharacterPose joints() const noexcept;

    /**
     * Advances the cycle by `distanceDelta` m when grounded and blends toward the jump pose when
     * airborne; `deltaTime` in seconds drives only the blend.
     */
    void update(float deltaTime, float distanceDelta, PlayerState state) noexcept;
    /** Returns to phase 0 and the run pose. */
    void reset() noexcept;

    /**
     * Model matrices for the fifteen parts posed by `joints`, indexed by Part, with the feet at
     * `feet` (world, m), facing -z; never allocates.
     */
    [[nodiscard]] std::array<math::Mat4, kPartCount>
    pose(math::Vec3 feet, const CharacterPose& joints) const noexcept;
    /** pose(feet, joints()). */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(math::Vec3 feet) const noexcept;
    /** Returns the current phase of the walk cycle, in radians. */
    [[nodiscard]] float phase() const noexcept;
    /** Returns the weight of the jump pose, in [0, 1]. */
    [[nodiscard]] float jumpWeight() const noexcept;

private:
    CharacterRig(const CharacterSkeleton& skeleton,
                 const std::array<AssetId, kPartCount>& meshes) noexcept;

    CharacterSkeleton skeleton_;
    float phase_{0.0F};      // radians in [0, 2π)
    float jumpWeight_{0.0F}; // 0 run, 1 jump pose
    std::array<AssetId, kPartCount> meshes_{};
};

} // namespace game
