#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/spring.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/world/kit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace game {

/**
 * The kitten's thirteen sockets, each in its parent's model space, m; read from kit.txt attach
 * lines.
 */
struct KittenSkeleton {
    math::Vec3 waist;         // on the hips
    math::Vec3 hipLeft;       // on the hips
    math::Vec3 hipRight;      // on the hips
    math::Vec3 tail;          // on the hips
    math::Vec3 neck;          // on the chest
    math::Vec3 shoulderLeft;  // on the chest
    math::Vec3 shoulderRight; // on the chest
    math::Vec3 elbow;         // on the upper arm
    math::Vec3 wrist;         // on the forearm
    math::Vec3 knee;          // on the thigh
    math::Vec3 hock;          // on the shank
    math::Vec3 tailMid;       // on the tail base
    math::Vec3 tailTip;       // on the tail mid

    /**
     * Reads the sockets of kitten_hips, kitten_chest, kitten_upper_arm, kitten_forearm,
     * kitten_thigh, kitten_shank, kitten_tail_base and kitten_tail_mid. Prints one line for each
     * that is missing and returns nullopt.
     */
    [[nodiscard]] static std::optional<KittenSkeleton> fromKit(const Kit& kit);
};

/** One side's leg angles, radians about x; all zero hangs both legs straight down. */
struct KittenSidePose {
    float upperArm{0.0F}; // positive swings back
    float forearm{0.0F};  // negative bends
    float frontPaw{0.0F}; // positive points the toes down
    float thigh{0.0F};    // positive swings back
    float shank{0.0F};    // positive bends
    float hindPaw{0.0F};  // positive points the toes down
};

/**
 * The kitten's whole pose as joint angles, radians about x unless noted. All zero stands on four
 * straight legs with the paws at y = 0 and the tail straight up.
 */
struct KittenPose {
    float lift{0.0F};      // m, hip joints above kRootHeight
    float yaw{0.0F};       // about y, the body turned toward +x, the kitten's right
    float turn{0.0F};      // about y where it stands: 0 runs down the track, pi faces back up it
    float hips{0.0F};      // positive pitches the nose down
    float chest{0.0F};     // positive pitches the nose down, on top of the hips
    float head{0.0F};      // positive nods down
    float headYaw{0.0F};   // about y, the head against the chest, toward +x
    float tailSweep{0.0F}; // about z at the tail's root, the tip toward +x
    float tailBase{0.0F};  // positive tips the link forward over the back
    float tailMid{0.0F};   // positive tips the link forward
    float tailTip{0.0F};   // positive tips the link forward
    KittenSidePose left{};
    KittenSidePose right{};
};

/**
 * Returns `a` at t = 0 and `b` at t = 1, every field blended linearly. The sibling of the
 * runner's lerp; the rig itself blends targets, not poses, so only tests call it.
 */
[[nodiscard]] KittenPose lerp(const KittenPose& a, const KittenPose& b, float t) noexcept;

/** One step of what the kitten follows, as its rig reads it. */
struct KittenMotion {
    float distance{0.0F}; // m along the track this step
    float playerX{0.0F};  // m, the runner's x; the kitten keeps kOffsetX beside it
    bool sit{false};      // a screen is up: sit down, unless the kitten is moving
    /** 0 runs down the track; 1 turned round to the menu's camera, in close at her feet. */
    float facing{0.0F};
};

/**
 * The kitten beside the runner, eighteen parts posed around a point on the floor. It chases the
 * player's lane with a short lag and turns into the change, head first. It stands, sits behind a
 * screen, and gallops by the distance run: each paw follows a path against the hips and stays
 * where it lands, and the spine arches and stretches. The tail follows on springs. Cosmetic: no
 * collider, never jumps. The gallop's phase is 0 as the left front paw lands.
 */
class KittenRig {
public:
    /** A rig part, parents before children; also the index into pose() and meshes(). */
    enum class Part : std::uint8_t {
        Hips,
        Chest,
        Head,
        UpperArmLeft,
        ForearmLeft,
        FrontPawLeft,
        UpperArmRight,
        ForearmRight,
        FrontPawRight,
        ThighLeft,
        ShankLeft,
        HindPawLeft,
        ThighRight,
        ShankRight,
        HindPawRight,
        TailBase,
        TailMid,
        TailTip,
    };

    static constexpr std::size_t kPartCount{18};
    static constexpr float kOffsetX{-0.65F}; // m; left of player's x
    static constexpr float kOffsetZ{0.3F};   // m; behind player's feet (+z)
    /** On the menu it sits in close, at her feet: its place by KittenMotion::facing. */
    static constexpr float kMenuOffsetX{-0.42F}; // m; just clear of her left foot
    static constexpr float kMenuOffsetZ{0.1F};   // m; beside her feet, not behind them
    static constexpr float kMenuTurn{math::kPi}; // radians about y: square to the menu's camera
    static constexpr float kLaneLag{0.08F};      // s, time constant toward the target x

    static constexpr float kRootHeight{0.22F};     // m, hip joints above the floor, legs straight
    static constexpr float kFrontPawHeight{0.04F}; // m, wrist above the sole
    static constexpr float kHindPawHeight{0.045F}; // m, hock above the sole
    static constexpr float kPoseBlend{12.0F};      // 1/s, stand <-> gallop
    static constexpr float kSitTime{0.3F};         // s, stand <-> sit

    static constexpr float kStrideLength{1.4F};   // m per gallop cycle, four footfalls
    static constexpr float kContactLength{0.14F}; // m the hips travel over a planted paw
    static constexpr float kPawLift{0.05F};       // m, a paw's rise in mid-swing
    static constexpr float kRideHeight{-0.03F};   // m, mean hip height against kRootHeight
    static constexpr float kBob{0.01F};           // m, each way; highest in the two flights
    /** Where in the cycle, as a share of it, each paw lands. */
    static constexpr float kLandFrontLeft{0.0F};  // the lead front paw
    static constexpr float kLandFrontRight{0.1F}; // the trailing one, a tenth of a cycle on
    static constexpr float kLandHindRight{0.5F};  // the hind pair, almost together
    static constexpr float kLandHindLeft{0.53F};
    static constexpr float kGather{0.36F}; // the share of the cycle where the back is most arched
    static constexpr float kHipsRock{math::radians(8.0F)};   // radians, each way about its mean
    static constexpr float kChestArch{math::radians(14.0F)}; // radians, each way about its mean
    static constexpr float kPawPitch{math::radians(35.0F)};  // toes down in mid-swing

    static constexpr float kTailSwing{math::radians(12.0F)}; // radians, the idle wag's amplitude
    static constexpr float kTailRate{8.0F};                  // radians/s, wag clock
    static constexpr float kTailBaseRate{20.0F};             // 1/s, spring of the tail's base
    static constexpr float kTailMidRate{13.0F};              // 1/s, softer
    static constexpr float kTailTipRate{8.0F};               // 1/s, softest: the tip trails
    static constexpr float kTailHold{0.8F}; // share of the hips' rock the tail's base gives back
    static constexpr float kMaxSweep{math::radians(35.0F)}; // radians, the tail trailing a turn

    static constexpr float kMaxYaw{math::radians(22.0F)};     // radians, the body into a turn
    static constexpr float kYawSpeed{6.0F};                   // m/s sideways for the full turn
    static constexpr float kYawRate{12.0F};                   // 1/s, spring of the body's turn
    static constexpr float kMaxHeadYaw{math::radians(40.0F)}; // radians, the head in the world
    static constexpr float kHeadReach{0.8F};    // m to the target lane for the full head turn
    static constexpr float kHeadYawRate{25.0F}; // 1/s, spring of the head's turn: it leads

    /**
     * Reads the thirteen sockets and the eighteen part assets from `kit`. Prints the reason and
     * returns nullopt when a socket or an asset is missing.
     */
    [[nodiscard]] static std::optional<KittenRig> create(const Kit& kit);
    /** The part meshes, indexed by Part. */
    [[nodiscard]] const std::array<AssetId, kPartCount>& meshes() const noexcept;

    /**
     * One step of `deltaTime` seconds. Eases x toward its place beside the player, which
     * `motion.facing` moves in to kMenuOffsetX on the menu, advances the gallop by
     * the distance and the wag clock by the time, moves the run and sit weights, and pulls the
     * turn and the tail toward where they should be.
     */
    void update(float deltaTime, const KittenMotion& motion) noexcept;
    /** Snaps x to `playerX + kOffsetX`; phase 0, standing, the tail in its curl and at rest. */
    void reset(float playerX) noexcept;

    /**
     * The joint angles of this frame: the stand eased into the sit or the gallop, with the turn
     * and the tail's springs on top.
     */
    [[nodiscard]] KittenPose joints() const noexcept;
    /**
     * Model matrices for the eighteen parts posed by `joints`, indexed by Part, with the kitten
     * at x() on the floor `floorY` at `z` (world, m; the caller passes playerZ + offsetZ() and
     * the floor there), facing -z turned on the spot by `joints.turn`. Never allocates.
     */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(float floorY, float z,
                                                          const KittenPose& joints) const noexcept;
    /** pose(floorY, z, joints()). */
    [[nodiscard]] std::array<math::Mat4, kPartCount> pose(float floorY, float z) const noexcept;

    /** Returns the kitten's current x, m; it lags the player's. */
    [[nodiscard]] float x() const noexcept;
    /**
     * Returns how far behind the player's feet the kitten is now, m toward +z: kOffsetZ in a run,
     * kMenuOffsetZ on the menu, eased between by the last step's KittenMotion::facing. The
     * caller poses it at playerZ + offsetZ().
     */
    [[nodiscard]] float offsetZ() const noexcept;
    /** Returns the gallop's phase, radians in [0, 2π). */
    [[nodiscard]] float phase() const noexcept;
    /** Returns the tail's clock, radians in [0, 2π). */
    [[nodiscard]] float tailPhase() const noexcept;
    /** Returns the weight of the gallop against standing, in [0, 1]. */
    [[nodiscard]] float runWeight() const noexcept;
    /** Returns the weight of the sit against standing, in [0, 1]. */
    [[nodiscard]] float sitWeight() const noexcept;

private:
    KittenRig(const KittenSkeleton& skeleton,
              const std::array<AssetId, kPartCount>& meshes) noexcept;

    KittenSkeleton skeleton_;
    float x_{kOffsetX};      // m, world
    float phase_{0.0F};      // radians in [0, 2π)
    float tailPhase_{0.0F};  // radians in [0, 2π)
    float runWeight_{0.0F};  // 0 standing, 1 gallop
    float sitWeight_{0.0F};  // 0 standing, 1 sitting
    float facing_{0.0F};     // the last step's KittenMotion::facing, in [0, 1]
    math::Spring yaw_;       // radians, the body's turn toward +x
    math::Spring headYaw_;   // radians, the head's turn in the world
    math::Spring tailSweep_; // radians
    math::Spring tailBase_;  // radians, the three links' own angles
    math::Spring tailMid_;
    math::Spring tailTip_;
    std::array<AssetId, kPartCount> meshes_{};
};

} // namespace game
