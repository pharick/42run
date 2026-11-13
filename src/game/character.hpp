#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/spring.hpp"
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
    float lift{0.0F};     // m, hips above kRootHeight
    float pelvis{0.0F};   // positive leans forward
    float chest{0.0F};    // positive leans forward
    float twist{0.0F};    // about y, the chest against the pelvis
    float roll{0.0F};     // about z, the chest leaning toward +x, the runner's right
    float head{0.0F};     // positive nods down
    float headRoll{0.0F}; // about z, the head against the chest, toward +x
    SidePose left;
    SidePose right;
};

/** Returns `a` at t = 0 and `b` at t = 1, every field blended linearly. */
[[nodiscard]] CharacterPose lerp(const CharacterPose& a, const CharacterPose& b, float t) noexcept;

/**
 * A leg's two angles, radians from straight down: the thigh positive back, the knee positive bent.
 */
struct LegAngles {
    float thigh{0.0F}; // from straight down
    float knee{0.0F};  // 0 straight
};

/**
 * Two-bone inverse kinematics in the leg's plane: the angles that put the ankle `forward` m ahead
 * of the hip and `down` m below it. A point out of reach is pulled in along its line, so the leg
 * is straight. Never allocates.
 */
[[nodiscard]] LegAngles solveLeg(float thighLength, float shinLength, float forward,
                                 float down) noexcept;

/** One step of the player's motion, as the rig reads it. */
struct CharacterMotion {
    float distance{0.0F};     // m along the track this step
    float lateralSpeed{0.0F}; // m/s, positive toward +x
    /**
     * The vertical speed over the jump's take-off speed: 1 leaving the ground, 0 at the apex,
     * -1 coming down onto a floor at the take-off height. Read only while airborne.
     */
    float rise{0.0F};
    PlayerState state{PlayerState::Grounded};
};

/**
 * The fifteen-part runner, posed around a feet point: standing, a distance-driven run cycle whose
 * planted foot does not slip, a jump that tucks and reaches for the ground, a dip of the hips on
 * take-off and on landing, and a lean into a lane change. The cycle's phase is 0 as the left
 * foot lands and pi as the right one does.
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
    static constexpr float kRootHeight{0.8F};    // m, hips above the feet, standing
    static constexpr float kPoseBlend{15.0F};    // 1/s, stand <-> run <-> jump pose
    static constexpr float kAnkleHeight{0.085F}; // m, ankle above the sole

    static constexpr float kStrideLength{3.2F};  // m per full cycle, two steps
    static constexpr float kContactLength{0.5F}; // m the hips travel over a planted foot
    static constexpr float kFootLift{0.28F};     // m, the ankle's rise in mid-swing
    static constexpr float kRideHeight{-0.03F};  // m, mean hip height against kRootHeight
    static constexpr float kBob{0.03F};          // m, each way; lowest in mid-stance
    static constexpr float kPelvisLean{math::radians(8.0F)};  // radians, forward
    static constexpr float kChestLean{math::radians(12.0F)};  // radians, on top of the pelvis
    static constexpr float kTwist{math::radians(10.0F)};      // chest against the leading leg
    static constexpr float kArmSwing{math::radians(35.0F)};   // radians, amplitude
    static constexpr float kElbowBend{math::radians(-75.0F)}; // radians, mean of the swing
    static constexpr float kArmSpread{math::radians(10.0F)};  // radians, away from the body
    static constexpr float kToePitch{math::radians(30.0F)};   // toe down in mid-swing

    static constexpr float kTakeoffDip{0.03F};             // m, the hips' dip as a jump starts
    static constexpr float kLandingDip{0.06F};             // m, the hips' dip on landing
    static constexpr float kDipRate{30.0F};                // 1/s, the spring of both dips
    static constexpr float kMaxRoll{math::radians(14.0F)}; // radians, the lean into a lane change
    static constexpr float kRollSpeed{8.0F};               // m/s sideways that gives the full lean
    static constexpr float kRollRate{20.0F};               // 1/s, the spring of the chest's lean
    static constexpr float kHeadRate{10.0F}; // 1/s, the spring of the head following it

    /**
     * Reads the ten sockets and the fifteen part assets from `kit`. Prints the reason and returns
     * nullopt when a socket or an asset is missing.
     */
    [[nodiscard]] static std::optional<CharacterRig> create(const Kit& kit);
    /** The part meshes, indexed by Part. */
    [[nodiscard]] const std::array<AssetId, kPartCount>& meshes() const noexcept;
    /**
     * The joint angles of this frame: standing eased into the run cycle by runWeight(), then
     * into the jump by jumpWeight(), with the hips' dip under both and the lean on top.
     */
    [[nodiscard]] CharacterPose joints() const noexcept;

    /**
     * One step of `deltaTime` seconds. Advances the cycle by the distance when grounded; moves
     * the run and jump weights; dips the hips as the state changes between ground and air; and
     * pulls the lean toward the sideways speed. Time drives the blends and the springs only.
     */
    void update(float deltaTime, const CharacterMotion& motion) noexcept;
    /** Returns to phase 0, standing. */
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
    /** Returns the weight of the run cycle against standing, in [0, 1]. */
    [[nodiscard]] float runWeight() const noexcept;

private:
    CharacterRig(const CharacterSkeleton& skeleton,
                 const std::array<AssetId, kPartCount>& meshes) noexcept;

    CharacterSkeleton skeleton_;
    float phase_{0.0F};      // radians in [0, 2π)
    float jumpWeight_{0.0F}; // 0 run, 1 jump pose
    float runWeight_{0.0F};  // 0 standing, 1 run cycle
    float rise_{0.0F};       // the last airborne step's CharacterMotion::rise, in [-1, 1]
    bool airborne_{false};   // the last step's state
    math::Spring dip_;       // m, the hips below their pose; kicked on take-off and landing
    math::Spring roll_;      // radians, the chest's lean into a lane change
    math::Spring headRoll_;  // radians, the head's lean in the world, following the chest's
    std::array<AssetId, kPartCount> meshes_{};
};

} // namespace game
