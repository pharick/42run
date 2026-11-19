#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/spring.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/play/player.hpp"
#include "game/world/kit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game {

/**
 * The runner's ten sockets, each in its parent's model space, m; read from kit.txt attach lines.
 */
struct RunnerSkeleton {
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
     * runner_thigh and runner_shin. Prints one line for each that is missing and returns nullopt.
     */
    [[nodiscard]] static std::optional<RunnerSkeleton> fromKit(const Kit& kit);
};

/** One side's joint angles, radians about x unless noted; all zero hangs straight down. */
struct RunnerSidePose {
    float upperArm{0.0F};  // positive swings back
    float armSpread{0.0F}; // about z, positive away from the body
    float elbow{0.0F};     // negative bends
    float thigh{0.0F};     // positive swings back
    float knee{0.0F};      // positive bends
    float foot{0.0F};      // positive points the toe down
};

/** A whole-body pose as joint angles, radians; all zero stands straight with the soles at y = 0. */
struct RunnerPose {
    float lift{0.0F};     // m, hips above kRootHeight
    float shift{0.0F};    // m, hips behind the feet point, toward +z
    float pelvis{0.0F};   // positive leans forward
    float chest{0.0F};    // positive leans forward
    float twist{0.0F};    // about y, the chest against the pelvis
    float roll{0.0F};     // about z, the chest leaning toward +x, the runner's right
    float head{0.0F};     // positive nods down
    float headRoll{0.0F}; // about z, the head against the chest, toward +x
    float turn{0.0F};     // about y at the feet point: 0 runs down the track, pi faces back up it
    RunnerSidePose left{};
    RunnerSidePose right{};
};

/** Returns `a` at t = 0 and `b` at t = 1, every field blended linearly. */
[[nodiscard]] RunnerPose lerp(const RunnerPose& a, const RunnerPose& b, float t) noexcept;

/** One step of the player's motion, as the rig reads it. */
struct RunnerMotion {
    float distance{0.0F};     // m along the track this step
    float lateralSpeed{0.0F}; // m/s, positive toward +x
    /**
     * The vertical speed over the jump's take-off speed: 1 leaving the ground, 0 at the apex,
     * -1 coming down onto a floor at the take-off height. Read only while airborne.
     */
    float rise{0.0F};
    PlayerState state{PlayerState::Grounded};
    bool crashed{false}; // the run ended on an obstacle: fall back and stay down
    bool idle{false};    // the menu is up: stand and wait, the hands up in front, breathing
    float facing{0.0F};  // 0 runs down the track, 1 turned round for the menu, by kMenuTurn
};

/**
 * The fifteen-part runner, posed around a feet point: standing, a distance-driven run cycle whose
 * planted foot does not slip, a jump that tucks and reaches for the ground, a dip of the hips on
 * take-off and on landing, and a lean into a lane change. The cycle's phase is 0 as the left
 * foot lands and pi as the right one does. A crash knocks it back onto its seat, where it sits
 * slumped and goes on breathing.
 */
class RunnerRig {
public:
    /** A rig part, parents before children; also the index into pose() and meshes(). */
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
    static constexpr float kHeadRate{10.0F}; // 1/s, the spring of the head following that lean

    /**
     * How far she turns for the menu, about y: not the half turn that would face its camera
     * square on, but 35 degrees short of it, toward the panel on her right, so she is seen
     * three-quarter on and looks to the menu.
     */
    static constexpr float kMenuTurn{math::radians(145.0F)};
    /** The idle pose of the menu: the forearms up in front, the head down to the hands. */
    static constexpr float kIdleArm{math::radians(10.0F)};     // radians, the upper arms back
    static constexpr float kIdleElbow{math::radians(-105.0F)}; // radians, the forearms up
    static constexpr float kIdleSpread{math::radians(-4.0F)};  // radians, the elbows in
    static constexpr float kIdleHead{math::radians(14.0F)};    // radians, the nod to the hands

    /** The fall's beats, seconds on its clock, which starts at the hit. */
    static constexpr float kImpactTime{0.07F}; // the hips stopped, the chest thrown forward
    static constexpr float kRecoilTime{0.22F}; // the arms up, the hips falling back
    static constexpr float kSeatTime{0.42F};   // the seat meets the floor
    static constexpr float kSlumpTime{1.0F};   // slumped, at rest

    static constexpr float kImpactHips{0.74F}; // m, hips above the feet point at the impact
    static constexpr float kSeatDepth{0.16F};  // m, the pelvis' underside below the hip joints
    static constexpr float kSeatBack{0.13F};   // m, the pelvis' rear edge behind the hip joints
    static constexpr float kFallShift{0.72F};  // m, hips behind the feet point, seated
    static constexpr float kFallFeet{0.25F};   // m, ankles behind the feet point, seated
    static constexpr float kSeatBounce{0.02F}; // m, the hips' rebound off the floor
    static constexpr float kBounceRate{25.0F}; // 1/s, how fast the rebound comes and goes

    static constexpr float kPantRate{9.0F};   // radians/s, the breath clock right after the fall
    static constexpr float kBreathRate{2.5F}; // radians/s, the breath clock at rest
    static constexpr float kCalmTime{4.0F};   // s after the seat for the panting to calm
    static constexpr float kPantChest{math::radians(6.0F)};   // radians each way, panting
    static constexpr float kBreathChest{math::radians(3.5F)}; // radians each way, at rest
    static constexpr float kBreathArm{0.8F};   // share of the breath the upper arms give back
    static constexpr float kBreathShrug{0.5F}; // share of it that spreads the arms: a shrug
    static constexpr float kBreathHead{0.5F};  // share of the breath the head gives back
    static constexpr float kBreathLag{0.6F};   // radians of the clock the head trails by

    /**
     * Reads the ten sockets and the fifteen part assets from `kit`. Prints the reason and returns
     * nullopt when a socket or an asset is missing.
     */
    [[nodiscard]] static std::optional<RunnerRig> create(const Kit& kit);
    /** The part meshes, indexed by Part. */
    [[nodiscard]] const std::array<AssetId, kPartCount>& meshes() const noexcept;
    /**
     * One step of `deltaTime` seconds. Advances the cycle by the distance when grounded; moves
     * the run and jump weights; dips the hips as the state changes between ground and air; and
     * pulls the lean toward the sideways speed. Time drives the blends and the springs only.
     * With `motion.crashed` the cycle and the jump stop: the first such step keeps the pose it
     * finds, and time runs the fall's clock and then the breath's. `motion.idle` moves the
     * idle weight and runs the idle breath; `motion.facing` is taken as it is, with no lag.
     */
    void update(float deltaTime, const RunnerMotion& motion) noexcept;
    /** Returns to phase 0, standing, facing down the track, with no fall. */
    void reset() noexcept;

    /**
     * The joint angles of this frame: standing eased into the run cycle by runWeight(), then
     * into the jump by jumpWeight(), with the hips' dip under both and the lean on top. After a
     * crash: the fall at fallTime(), from the pose at the hit, with the breath on the slump.
     * On the menu the idle pose lies over the stand by idleWeight(), with a breath of its own,
     * and `turn` is kMenuTurn eased by the last step's RunnerMotion::facing.
     */
    [[nodiscard]] RunnerPose joints() const noexcept;
    /**
     * Model matrices for the fifteen parts posed by `joints`, indexed by Part, with the feet at
     * `feet` (world, m), facing -z turned about that point by `joints.turn`. Never allocates.
     */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(math::Vec3 feet,
                                                          const RunnerPose& joints) const noexcept;
    /** pose(feet, joints()). */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(math::Vec3 feet) const noexcept;
    /** Returns the phase of the run cycle, radians in [0, 2π). */
    [[nodiscard]] float phase() const noexcept;
    /** Returns the weight of the jump pose, in [0, 1]. */
    [[nodiscard]] float jumpWeight() const noexcept;
    /** Returns the weight of the run cycle against standing, in [0, 1]. */
    [[nodiscard]] float runWeight() const noexcept;
    /** Returns the weight of the menu's idle pose over everything else, in [0, 1]. */
    [[nodiscard]] float idleWeight() const noexcept;
    /**
     * Returns the fall's clock, seconds since the hit; 0 while the run goes on. It waits at
     * kRecoilTime while a crash in the air is still coming down.
     */
    [[nodiscard]] float fallTime() const noexcept;
    /** Returns the breath clock, radians in [0, 2π); it runs once the seat has landed. */
    [[nodiscard]] float breathPhase() const noexcept;

private:
    RunnerRig(const RunnerSkeleton& skeleton,
              const std::array<AssetId, kPartCount>& meshes) noexcept;

    /**
     * The crashed half of update(): keeps the pose of the first such step as what the fall
     * starts from, then runs the fall's clock by `deltaTime` seconds and, once seated, the
     * breath's. `airborne` holds the clock in the recoil until the feet are down.
     */
    void advanceFall(float deltaTime, bool airborne) noexcept;

    RunnerSkeleton skeleton_;
    float phase_{0.0F};       // radians in [0, 2π)
    float jumpWeight_{0.0F};  // 0 run, 1 jump pose
    float runWeight_{0.0F};   // 0 standing, 1 run cycle
    float idleWeight_{0.0F};  // 0 the run's poses, 1 the menu's idle pose
    float idlePhase_{0.0F};   // radians in [0, 2π), the idle breath's clock
    float facing_{0.0F};      // the last step's RunnerMotion::facing, in [0, 1]
    float rise_{0.0F};        // the last airborne step's RunnerMotion::rise, in [-1, 1]
    bool airborne_{false};    // the last step's state
    bool crashed_{false};     // the last step's RunnerMotion::crashed
    float fallTime_{0.0F};    // seconds on the fall's clock
    float breathPhase_{0.0F}; // radians in [0, 2π)
    RunnerPose hitPose_;      // the joints at the hit, what the fall starts from
    math::Spring dip_;        // m, the hips below their pose; kicked on take-off and landing
    math::Spring roll_;       // radians, the chest's lean into a lane change
    math::Spring headRoll_;   // radians, the head's lean in the world, following the chest's
    std::array<AssetId, kPartCount> meshes_{};
};

} // namespace game
