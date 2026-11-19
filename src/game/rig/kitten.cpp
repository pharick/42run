#include "game/rig/kitten.hpp"

#include "engine/math/constants.hpp"
#include "game/rig/leg.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace game {

namespace {

/** The kit asset drawn for each part, indexed by KittenRig::Part. */
constexpr std::array<std::string_view, KittenRig::kPartCount> kPartAssets{
    "kitten_hips",      "kitten_chest",     "kitten_head",      "kitten_upper_arm",
    "kitten_forearm",   "kitten_front_paw", "kitten_upper_arm", "kitten_forearm",
    "kitten_front_paw", "kitten_thigh",     "kitten_shank",     "kitten_hind_paw",
    "kitten_thigh",     "kitten_shank",     "kitten_hind_paw",  "kitten_tail_base",
    "kitten_tail_mid",  "kitten_tail_tip",
};

/** The share of the gallop one paw is planted for. */
constexpr float kContact{KittenRig::kContactLength / KittenRig::kStrideLength};
/** The share of the cycle where the hips are lowest: the front pair on the ground. */
constexpr float kLowest{0.1F};
constexpr float kHipsMean{math::radians(2.0F)};  // radians, the gallop's hips pitch at rest
constexpr float kChestMean{math::radians(6.0F)}; // radians, the gallop's chest pitch at rest

/** Where one paw should be. */
struct PawTarget {
    float forward{0.0F}; // m ahead of where it stands under a straight leg
    float rise{0.0F};    // m, the sole above the floor
    float pitch{0.0F};   // radians, the sole from level, toes down
};

/**
 * A pose as targets: how high the hips ride, how the spine is pitched, where the head looks and
 * where the four paws are. The legs' angles are solved from it, so the paws are where it says
 * whatever the spine does, and two of these blend into a third that still stands on the floor.
 */
struct KittenTargets {
    float lift{0.0F};     // m, hip joints against kRootHeight
    float hips{0.0F};     // radians, positive nose down
    float chest{0.0F};    // radians, on top of the hips
    float gaze{0.0F};     // radians, the head's pitch in the world; negative looks up
    float tailBase{0.0F}; // radians, the three links' curl
    float tailMid{0.0F};
    float tailTip{0.0F};
    PawTarget frontLeft{};
    PawTarget frontRight{};
    PawTarget hindLeft{};
    PawTarget hindRight{};
};

/** Standing: the legs a little bent, the front paws just behind the shoulders, the tail a question
 * mark. */
constexpr KittenTargets kStand{
    .lift = -0.012F,
    .gaze = math::radians(-6.0F),
    .tailBase = math::radians(-30.0F),
    .tailMid = math::radians(40.0F),
    .tailTip = math::radians(55.0F),
    .frontLeft = {.forward = -0.02F},
    .frontRight = {.forward = -0.02F},
};
/**
 * Sitting: the hips down and pitched back, the hind legs folded under them, the front legs
 * straight under the shoulders, which have come back with the spine; the tail laid behind.
 */
constexpr KittenTargets kSit{
    .lift = -0.13F,
    .hips = math::radians(-45.0F),
    .chest = math::radians(-2.0F),
    .gaze = math::radians(-5.0F),
    .tailBase = math::radians(-42.0F),
    .tailMid = math::radians(-5.0F),
    .tailTip = math::radians(25.0F),
    .frontLeft = {.forward = -0.049F},
    .frontRight = {.forward = -0.049F},
    .hindLeft = {.forward = 0.015F},
    .hindRight = {.forward = 0.015F},
};
/** The gallop's tail: streamed back behind the run. */
constexpr float kStreamBase{math::radians(-65.0F)};
constexpr float kStreamMid{math::radians(15.0F)};
constexpr float kStreamTip{math::radians(15.0F)};
constexpr float kGallopGaze{math::radians(-2.0F)}; // radians, level through the whole stride

PawTarget lerp(const PawTarget& a, const PawTarget& b, float t) noexcept {
    return {
        .forward = std::lerp(a.forward, b.forward, t),
        .rise = std::lerp(a.rise, b.rise, t),
        .pitch = std::lerp(a.pitch, b.pitch, t),
    };
}

KittenTargets lerp(const KittenTargets& a, const KittenTargets& b, float t) noexcept {
    return {
        .lift = std::lerp(a.lift, b.lift, t),
        .hips = std::lerp(a.hips, b.hips, t),
        .chest = std::lerp(a.chest, b.chest, t),
        .gaze = std::lerp(a.gaze, b.gaze, t),
        .tailBase = std::lerp(a.tailBase, b.tailBase, t),
        .tailMid = std::lerp(a.tailMid, b.tailMid, t),
        .tailTip = std::lerp(a.tailTip, b.tailTip, t),
        .frontLeft = lerp(a.frontLeft, b.frontLeft, t),
        .frontRight = lerp(a.frontRight, b.frontRight, t),
        .hindLeft = lerp(a.hindLeft, b.hindLeft, t),
        .hindRight = lerp(a.hindRight, b.hindRight, t),
    };
}

KittenSidePose lerp(const KittenSidePose& a, const KittenSidePose& b, float t) noexcept {
    return {
        .upperArm = std::lerp(a.upperArm, b.upperArm, t),
        .forearm = std::lerp(a.forearm, b.forearm, t),
        .frontPaw = std::lerp(a.frontPaw, b.frontPaw, t),
        .thigh = std::lerp(a.thigh, b.thigh, t),
        .shank = std::lerp(a.shank, b.shank, t),
        .hindPaw = std::lerp(a.hindPaw, b.hindPaw, t),
    };
}

/**
 * One paw in the gallop at `u`, its place in the cycle in [0, 1) with 0 as it lands. Planted, it
 * moves back against the hips at the ground speed; in the swing it follows the runner's cubic,
 * which leaves the ground and meets it again at that speed.
 */
PawTarget pawAt(float u) noexcept {
    const float half = KittenRig::kContactLength / 2.0F;
    if (u < kContact) {
        return {.forward = half - (KittenRig::kStrideLength * u)};
    }
    const float t = (u - kContact) / (1.0F - kContact);
    const float ease = math::smoothstep(t);
    const float speed = -KittenRig::kStrideLength * (1.0F - kContact); // m per unit t
    const float arc = std::sin(math::kPi * t);
    return {
        .forward = (half * ((2.0F * ease) - 1.0F)) + (speed * (t - ease)),
        .rise = KittenRig::kPawLift * arc,
        .pitch = KittenRig::kPawPitch * arc,
    };
}

/** `cycles` less the whole cycles in it: a place in the cycle, in [0, 1). */
float wrapCycle(float cycles) noexcept {
    return cycles - std::floor(cycles);
}

/**
 * The gallop at `phase`, radians. A half-bound: the front paws land a tenth of a cycle apart,
 * the hind pair almost together half a cycle later, and between the pairs the kitten is in the
 * air, gathered with the back arched or stretched out long.
 */
KittenTargets gallopTargets(float phase) noexcept {
    const float u = phase / math::kTau;
    // 1 where the back is most arched, in the gathered flight; -1 half a cycle on, stretched.
    const float arch = std::cos(math::kTau * (u - KittenRig::kGather));
    const float rock = KittenRig::kHipsRock * arch;
    return {
        // Lowest as each pair takes the ground, highest in the two flights between: twice a
        // cycle.
        .lift = KittenRig::kRideHeight -
                (KittenRig::kBob * std::cos(2.0F * math::kTau * (u - kLowest))),
        .hips = kHipsMean + rock,
        .chest = kChestMean + (KittenRig::kChestArch * arch),
        .gaze = kGallopGaze,
        // The tail gives back most of the hips' rock, each link less than the one before: it
        // tries to stay where it is while the spine pitches under it.
        .tailBase = kStreamBase - (KittenRig::kTailHold * rock),
        .tailMid = kStreamMid - (0.5F * KittenRig::kTailHold * rock),
        .tailTip = kStreamTip - (0.25F * KittenRig::kTailHold * rock),
        .frontLeft = pawAt(wrapCycle(u - KittenRig::kLandFrontLeft)),
        .frontRight = pawAt(wrapCycle(u - KittenRig::kLandFrontRight)),
        .hindLeft = pawAt(wrapCycle(u - KittenRig::kLandHindLeft)),
        .hindRight = pawAt(wrapCycle(u - KittenRig::kLandHindRight)),
    };
}

/** The stand eased into the sit by `sit`, then into the gallop by `run`, both in [0, 1]. */
KittenTargets blendedTargets(float phase, float run, float sit) noexcept {
    const KittenTargets still = lerp(kStand, kSit, math::smoothstep(sit));
    return lerp(still, gallopTargets(phase), math::smoothstep(run));
}

/** `v` turned about x by `angle`, radians: where a pitched part carries one of its sockets. */
math::Vec3 pitched(const math::Vec3& v, float angle) noexcept {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return math::Vec3(v.x, (v.y * c) - (v.z * s), (v.y * s) + (v.z * c));
}

/**
 * The joint angles that meet `targets`. The tail's three angles are the targets' curl as it is;
 * the yaw, the head's yaw and the sweep stay zero.
 */
KittenPose poseOf(const KittenTargets& targets, const KittenSkeleton& skeleton) noexcept {
    const float hipHeight = KittenRig::kRootHeight + targets.lift;
    const float spine = targets.hips + targets.chest; // the chest's pitch in the world

    // Where the spine carries the shoulders, against the hip joints. The hips' pitch turns
    // about the hip joints and leaves them where they are; the shoulders it moves. The left
    // shoulder stands for both: the pair differ in x only.
    const math::Vec3 shoulder =
        pitched(skeleton.waist, targets.hips) + pitched(skeleton.shoulderLeft, spine);
    const float shoulderRest = skeleton.waist.z + skeleton.shoulderLeft.z;

    KittenPose pose{
        .lift = targets.lift,
        .hips = targets.hips,
        .chest = targets.chest,
        .head = targets.gaze - spine, // against both pitches: the gaze is the target's own
        .tailBase = targets.tailBase,
        .tailMid = targets.tailMid,
        .tailTip = targets.tailTip,
    };

    const auto front = [&](const PawTarget& paw, KittenSidePose& side) {
        // A paw's place is given against the shoulder's place at rest, so it stays put on the
        // floor while the spine moves the shoulder over it. The elbow points back where a knee
        // points forward: solve the mirror image and turn the angles round.
        const float forward = (shoulderRest + paw.forward) - shoulder.z;
        const float down = hipHeight + shoulder.y - KittenRig::kFrontPawHeight - paw.rise;
        const LegAngles mirror =
            solveLeg(math::length(skeleton.elbow), math::length(skeleton.wrist), -forward, down);
        const float upper = -mirror.thigh; // from straight down, positive back
        const float bend = -mirror.knee;   // the forearm bends with negative angles
        side.upperArm = upper - spine;     // the arm hangs from the pitched chest
        side.forearm = bend;
        side.frontPaw = paw.pitch - (upper + bend);
    };
    const auto hind = [&](const PawTarget& paw, KittenSidePose& side) {
        const LegAngles leg =
            solveLeg(math::length(skeleton.knee), math::length(skeleton.hock), paw.forward,
                     hipHeight - KittenRig::kHindPawHeight - paw.rise);
        side.thigh = leg.thigh - targets.hips; // the thigh hangs from the pitched hips
        side.shank = leg.knee;
        side.hindPaw = paw.pitch - (leg.thigh + leg.knee);
    };
    front(targets.frontLeft, pose.left);
    front(targets.frontRight, pose.right);
    hind(targets.hindLeft, pose.left);
    hind(targets.hindRight, pose.right);
    return pose;
}

} // namespace

KittenPose lerp(const KittenPose& a, const KittenPose& b, float t) noexcept {
    return {
        .lift = std::lerp(a.lift, b.lift, t),
        .yaw = std::lerp(a.yaw, b.yaw, t),
        .turn = std::lerp(a.turn, b.turn, t),
        .hips = std::lerp(a.hips, b.hips, t),
        .chest = std::lerp(a.chest, b.chest, t),
        .head = std::lerp(a.head, b.head, t),
        .headYaw = std::lerp(a.headYaw, b.headYaw, t),
        .tailSweep = std::lerp(a.tailSweep, b.tailSweep, t),
        .tailBase = std::lerp(a.tailBase, b.tailBase, t),
        .tailMid = std::lerp(a.tailMid, b.tailMid, t),
        .tailTip = std::lerp(a.tailTip, b.tailTip, t),
        .left = lerp(a.left, b.left, t),
        .right = lerp(a.right, b.right, t),
    };
}

/* KittenSkeleton */

std::optional<KittenSkeleton> KittenSkeleton::fromKit(const Kit& kit) {
    bool complete = true;
    // One socket of one asset; prints the missing one, so the kit line to add is named.
    const auto socket = [&kit, &complete](std::string_view asset, std::string_view point) {
        const std::optional<math::Vec3> offset = kit.attach(asset, point);
        if (!offset) {
            std::cerr << "game: " << asset << " has no '" << point << "' attach line\n";
            complete = false;
        }
        return offset.value_or(math::Vec3{});
    };

    const KittenSkeleton skeleton{
        .waist = socket("kitten_hips", "waist"),
        .hipLeft = socket("kitten_hips", "hip_l"),
        .hipRight = socket("kitten_hips", "hip_r"),
        .tail = socket("kitten_hips", "tail"),
        .neck = socket("kitten_chest", "neck"),
        .shoulderLeft = socket("kitten_chest", "shoulder_l"),
        .shoulderRight = socket("kitten_chest", "shoulder_r"),
        .elbow = socket("kitten_upper_arm", "elbow"),
        .wrist = socket("kitten_forearm", "wrist"),
        .knee = socket("kitten_thigh", "knee"),
        .hock = socket("kitten_shank", "hock"),
        .tailMid = socket("kitten_tail_base", "mid"),
        .tailTip = socket("kitten_tail_mid", "tip"),
    };
    if (!complete) {
        return std::nullopt;
    }
    return skeleton;
}

/* KittenRig */

std::optional<KittenRig> KittenRig::create(const Kit& kit) {
    const std::optional<KittenSkeleton> skeleton = KittenSkeleton::fromKit(kit);
    if (!skeleton) {
        return std::nullopt; // fromKit printed the reason
    }
    std::array<AssetId, kPartCount> meshes{};
    if (!kit.resolve(kPartAssets, meshes, "kitten")) {
        return std::nullopt; // resolve printed the reason
    }
    return KittenRig(*skeleton, meshes);
}

const std::array<AssetId, KittenRig::kPartCount>& KittenRig::meshes() const noexcept {
    return meshes_;
}

void KittenRig::update(float deltaTime, const KittenMotion& motion) noexcept {
    facing_ = std::clamp(motion.facing, 0.0F, 1.0F); // the game's to say, with no lag

    // Ease x toward the target: beside the player in a run, in close at her feet on the menu.
    const float targetX =
        motion.playerX + std::lerp(kOffsetX, kMenuOffsetX, math::smoothstep(facing_));
    const float alpha = 1.0F - std::exp(-deltaTime / kLaneLag);
    x_ += (targetX - x_) * alpha;
    // What is left of the way, and the speed the ease is covering it at.
    const float gap = targetX - x_;
    const float turn = std::clamp((gap / kLaneLag) / kYawSpeed, -1.0F, 1.0F);

    // Advance the gallop and the tail clock
    phase_ += motion.distance / kStrideLength * math::kTau;
    phase_ = math::wrapTau(phase_);
    tailPhase_ += deltaTime * kTailRate;
    tailPhase_ = math::wrapTau(tailPhase_);

    // The gallop comes in while the kitten covers ground. The sit comes in behind a screen,
    // and only once it stands still.
    const bool moving = motion.distance > 0.0F;
    runWeight_ =
        std::clamp(runWeight_ + ((moving ? deltaTime : -deltaTime) * kPoseBlend), 0.0F, 1.0F);
    const bool sitting = motion.sit && !moving;
    sitWeight_ =
        std::clamp(sitWeight_ + ((sitting ? deltaTime : -deltaTime) / kSitTime), 0.0F, 1.0F);

    // The body turns into a lane change by the sideways speed. The head turns by how far the
    // target lane still is, which is at its most on the first step, and on a faster spring: it
    // looks where it is going before the body follows.
    yaw_.update(turn * kMaxYaw, kYawRate, deltaTime);
    headYaw_.update(std::clamp(gap / kHeadReach, -1.0F, 1.0F) * kMaxHeadYaw, kHeadYawRate,
                    deltaTime);

    // Each link of the tail chases its angle on a softer spring than the one before, so a
    // change runs down the tail and the tip arrives last. The sweep trails the turn, and wags
    // on the clock while the kitten is not galloping.
    const KittenTargets targets = blendedTargets(phase_, runWeight_, sitWeight_);
    tailBase_.update(targets.tailBase, kTailBaseRate, deltaTime);
    tailMid_.update(targets.tailMid, kTailMidRate, deltaTime);
    tailTip_.update(targets.tailTip, kTailTipRate, deltaTime);
    const float wag = kTailSwing * std::sin(tailPhase_) * (1.0F - math::smoothstep(runWeight_));
    tailSweep_.update(wag - (turn * kMaxSweep), kTailBaseRate, deltaTime);
}

void KittenRig::reset(float playerX) noexcept {
    x_ = playerX + kOffsetX;
    phase_ = 0.0F;
    tailPhase_ = 0.0F;
    runWeight_ = 0.0F;
    sitWeight_ = 0.0F;
    facing_ = 0.0F;
    yaw_ = {};
    headYaw_ = {};
    tailSweep_ = {};
    // The tail starts in the stand's curl, not on its way there.
    tailBase_ = {.value = kStand.tailBase};
    tailMid_ = {.value = kStand.tailMid};
    tailTip_ = {.value = kStand.tailTip};
}

KittenPose KittenRig::joints() const noexcept {
    KittenPose pose = poseOf(blendedTargets(phase_, runWeight_, sitWeight_), skeleton_);
    // The springs hold the turn and the tail. The head's spring is its turn in the world, and
    // the joint is that against the body's.
    pose.yaw = yaw_.value;
    pose.turn = math::kPi * math::smoothstep(facing_); // round to the menu's camera, and back
    pose.headYaw = headYaw_.value - yaw_.value;
    pose.tailSweep = tailSweep_.value;
    pose.tailBase = tailBase_.value;
    pose.tailMid = tailMid_.value;
    pose.tailTip = tailTip_.value;
    return pose;
}

std::array<math::Mat4, KittenRig::kPartCount>
KittenRig::pose(float floorY, float z, const KittenPose& joints) const noexcept {
    std::array<math::Mat4, kPartCount> matrices{};

    // The meshes face +z and the run goes toward -z: the root turns around, less the yaw, which
    // turns it toward +x. Every joint angle after it is in model space, where the kitten's
    // right is -x: a turn toward +x is a negative one there.
    const math::Vec3 root(x_, floorY + kRootHeight + joints.lift, z);
    const math::Mat4 hips = math::translate(root) *
                            math::rotateY(math::kPi - joints.yaw + joints.turn) *
                            math::rotateX(joints.hips);
    const math::Mat4 chest = hips * math::translate(skeleton_.waist) * math::rotateX(joints.chest);

    matrices[static_cast<std::size_t>(Part::Hips)] = hips;
    matrices[static_cast<std::size_t>(Part::Chest)] = chest;
    matrices[static_cast<std::size_t>(Part::Head)] = chest * math::translate(skeleton_.neck) *
                                                     math::rotateY(-joints.headYaw) *
                                                     math::rotateX(joints.head);

    // A limb's three parts are consecutive in Part, parent first, so each is built on the one
    // before it: `first` is the part at the top, the three sockets run down from it.
    const auto limb = [&](Part first, const math::Mat4& parent, const math::Vec3& top,
                          const math::Vec3& middle, const math::Vec3& bottom, float topAngle,
                          float middleAngle, float bottomAngle) {
        const auto i = static_cast<std::size_t>(first);
        matrices[i] = parent * math::translate(top) * math::rotateX(topAngle);
        matrices[i + 1] = matrices[i] * math::translate(middle) * math::rotateX(middleAngle);
        matrices[i + 2] = matrices[i + 1] * math::translate(bottom) * math::rotateX(bottomAngle);
    };
    const auto legs = [&](Part arm, Part leg, const math::Vec3& shoulder, const math::Vec3& hip,
                          const KittenSidePose& side) {
        limb(arm, chest, shoulder, skeleton_.elbow, skeleton_.wrist, side.upperArm, side.forearm,
             side.frontPaw);
        limb(leg, hips, hip, skeleton_.knee, skeleton_.hock, side.thigh, side.shank, side.hindPaw);
    };
    legs(Part::UpperArmLeft, Part::ThighLeft, skeleton_.shoulderLeft, skeleton_.hipLeft,
         joints.left);
    legs(Part::UpperArmRight, Part::ThighRight, skeleton_.shoulderRight, skeleton_.hipRight,
         joints.right);

    // The tail sweeps sideways at its root, then each link tips about its own x.
    const math::Mat4 tailRoot =
        hips * math::translate(skeleton_.tail) * math::rotateZ(joints.tailSweep);
    limb(Part::TailBase, tailRoot, math::Vec3(0.0F, 0.0F, 0.0F), skeleton_.tailMid,
         skeleton_.tailTip, joints.tailBase, joints.tailMid, joints.tailTip);

    return matrices;
}

std::array<math::Mat4, KittenRig::kPartCount> KittenRig::pose(float floorY,
                                                              float z) const noexcept {
    return pose(floorY, z, joints());
}

float KittenRig::x() const noexcept {
    return x_;
}

float KittenRig::offsetZ() const noexcept {
    return std::lerp(kOffsetZ, kMenuOffsetZ, math::smoothstep(facing_));
}

float KittenRig::phase() const noexcept {
    return phase_;
}

float KittenRig::tailPhase() const noexcept {
    return tailPhase_;
}

float KittenRig::runWeight() const noexcept {
    return runWeight_;
}

float KittenRig::sitWeight() const noexcept {
    return sitWeight_;
}

KittenRig::KittenRig(const KittenSkeleton& skeleton,
                     const std::array<AssetId, kPartCount>& meshes) noexcept
    : skeleton_{skeleton}, meshes_{meshes} {
    reset(0.0F);
}

} // namespace game
