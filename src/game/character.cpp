#include "game/character.hpp"

#include "engine/math/constants.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace game {

namespace {

/** The kit asset drawn for each part, indexed by CharacterRig::Part. */
constexpr std::array<std::string_view, CharacterRig::kPartCount> kPartAssets{
    "runner_pelvis", "runner_chest",     "runner_head",    "runner_upper_arm", "runner_forearm",
    "runner_hand",   "runner_upper_arm", "runner_forearm", "runner_hand",      "runner_thigh",
    "runner_shin",   "runner_foot",      "runner_thigh",   "runner_shin",      "runner_foot"};

SidePose lerp(const SidePose& a, const SidePose& b, float t) noexcept {
    return {
        .upperArm = std::lerp(a.upperArm, b.upperArm, t),
        .armSpread = std::lerp(a.armSpread, b.armSpread, t),
        .elbow = std::lerp(a.elbow, b.elbow, t),
        .thigh = std::lerp(a.thigh, b.thigh, t),
        .knee = std::lerp(a.knee, b.knee, t),
        .foot = std::lerp(a.foot, b.foot, t),
    };
}

} // namespace

CharacterPose lerp(const CharacterPose& a, const CharacterPose& b, float t) noexcept {
    return {
        .lift = std::lerp(a.lift, b.lift, t),
        .pelvis = std::lerp(a.pelvis, b.pelvis, t),
        .chest = std::lerp(a.chest, b.chest, t),
        .twist = std::lerp(a.twist, b.twist, t),
        .head = std::lerp(a.head, b.head, t),
        .left = lerp(a.left, b.left, t),
        .right = lerp(a.right, b.right, t),
    };
}

/* CharacterSkeleton */

std::optional<CharacterSkeleton> CharacterSkeleton::fromKit(const Kit& kit) {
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

    const CharacterSkeleton skeleton{
        .waist = socket("runner_pelvis", "waist"),
        .hipLeft = socket("runner_pelvis", "hip_l"),
        .hipRight = socket("runner_pelvis", "hip_r"),
        .neck = socket("runner_chest", "neck"),
        .shoulderLeft = socket("runner_chest", "shoulder_l"),
        .shoulderRight = socket("runner_chest", "shoulder_r"),
        .elbow = socket("runner_upper_arm", "elbow"),
        .wrist = socket("runner_forearm", "wrist"),
        .knee = socket("runner_thigh", "knee"),
        .ankle = socket("runner_shin", "ankle"),
    };
    if (!complete) {
        return std::nullopt;
    }
    return skeleton;
}

/* CharacterRig */

std::optional<CharacterRig> CharacterRig::create(const Kit& kit) {
    const std::optional<CharacterSkeleton> skeleton = CharacterSkeleton::fromKit(kit);
    if (!skeleton) {
        return std::nullopt; // fromKit printed the reason
    }
    std::array<AssetId, kPartCount> meshes{};
    if (!kit.resolve(kPartAssets, meshes, "character")) {
        return std::nullopt; // resolve printed the reason
    }
    return CharacterRig(*skeleton, meshes);
}

const std::array<AssetId, CharacterRig::kPartCount>& CharacterRig::meshes() const noexcept {
    return meshes_;
}

CharacterPose CharacterRig::joints() const noexcept {
    // The run: straight limbs on one sine, the arms opposite the legs, the hips bobbing up.
    const float swing = std::sin(phase_);
    const CharacterPose run{
        .lift = kBob * std::abs(swing),
        .left = {.upperArm = -swing * kArmSwing, .thigh = swing * kLegSwing},
        .right = {.upperArm = swing * kArmSwing, .thigh = -swing * kLegSwing},
    };
    // The jump pose is the rest pose: every joint straight.
    return lerp(run, CharacterPose{}, jumpWeight_);
}

void CharacterRig::update(float deltaTime, float distanceDelta, PlayerState state) noexcept {
    // Update the walk cycle phase based on distance traveled when grounded
    if (state == PlayerState::Grounded) {
        phase_ += (distanceDelta / kStrideLength) * math::kTau;
        phase_ = math::wrapTau(phase_);
    }

    // Update jump weight based on player state
    if (state == PlayerState::Airborne) {
        jumpWeight_ = std::min(jumpWeight_ + (deltaTime * kPoseBlend), 1.0F);
    } else {
        jumpWeight_ = std::max(jumpWeight_ - (deltaTime * kPoseBlend), 0.0F);
    }
}

void CharacterRig::reset() noexcept {
    phase_ = 0.0F;
    jumpWeight_ = 0.0F;
}

std::array<math::Mat4, CharacterRig::kPartCount>
CharacterRig::pose(math::Vec3 feet, const CharacterPose& joints) const noexcept {
    std::array<math::Mat4, kPartCount> matrices{};

    // The meshes face +z and the run goes toward -z: the root turns around, and every joint
    // angle after it is in model space.
    const math::Vec3 hips = feet + math::Vec3(0.0F, kRootHeight + joints.lift, 0.0F);
    const math::Mat4 pelvis =
        math::translate(hips) * math::rotateY(math::kPi) * math::rotateX(joints.pelvis);
    const math::Mat4 chest = pelvis * math::translate(skeleton_.waist) *
                             math::rotateY(joints.twist) * math::rotateX(joints.chest);

    matrices[static_cast<std::size_t>(Part::Pelvis)] = pelvis;
    matrices[static_cast<std::size_t>(Part::Chest)] = chest;
    matrices[static_cast<std::size_t>(Part::Head)] =
        chest * math::translate(skeleton_.neck) * math::rotateX(joints.head);

    // A limb's three parts are consecutive in Part, parent first, so each is built on the one
    // before it. `outward` is the sign that spreads this side's arm away from the body.
    const auto arm = [&](Part upperArm, const math::Vec3& shoulder, const SidePose& side,
                         float outward) {
        const auto i = static_cast<std::size_t>(upperArm);
        matrices[i] = chest * math::translate(shoulder) * math::rotateZ(outward * side.armSpread) *
                      math::rotateX(side.upperArm);
        matrices[i + 1] =
            matrices[i] * math::translate(skeleton_.elbow) * math::rotateX(side.elbow);
        matrices[i + 2] = matrices[i + 1] * math::translate(skeleton_.wrist); // the hand is rigid
    };
    const auto leg = [&](Part thigh, const math::Vec3& hip, const SidePose& side) {
        const auto i = static_cast<std::size_t>(thigh);
        matrices[i] = pelvis * math::translate(hip) * math::rotateX(side.thigh);
        matrices[i + 1] = matrices[i] * math::translate(skeleton_.knee) * math::rotateX(side.knee);
        matrices[i + 2] =
            matrices[i + 1] * math::translate(skeleton_.ankle) * math::rotateX(side.foot);
    };

    arm(Part::UpperArmLeft, skeleton_.shoulderLeft, joints.left, -1.0F);
    arm(Part::UpperArmRight, skeleton_.shoulderRight, joints.right, 1.0F);
    leg(Part::ThighLeft, skeleton_.hipLeft, joints.left);
    leg(Part::ThighRight, skeleton_.hipRight, joints.right);

    return matrices;
}

std::array<math::Mat4, CharacterRig::kPartCount>
CharacterRig::pose(math::Vec3 feet) const noexcept {
    return pose(feet, joints());
}

float CharacterRig::phase() const noexcept {
    return phase_;
}

float CharacterRig::jumpWeight() const noexcept {
    return jumpWeight_;
}

CharacterRig::CharacterRig(const CharacterSkeleton& skeleton,
                           const std::array<AssetId, kPartCount>& meshes) noexcept
    : skeleton_{skeleton}, meshes_{meshes} {}

} // namespace game
