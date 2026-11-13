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

constexpr float kMinReach{1.0e-3F}; // m, the shortest hip-to-ankle line solveLeg accepts
/** How far the elbow closes with the arm's forward swing, as a share of the swing's angle. */
constexpr float kElbowFollow{0.3F};
/** The share of the cycle one foot is planted for. */
constexpr float kContact{CharacterRig::kContactLength / CharacterRig::kStrideLength};

/**
 * One leg's thigh, knee and foot at `u`, its place in the cycle in [0, 1) with 0 as its foot
 * lands; the arm fields stay zero. `hipHeight` is the hips above the floor, m, and `lean` the
 * pelvis' forward lean, radians, which the leg hangs from.
 */
SidePose legAt(float u, float hipHeight, float lean, const CharacterSkeleton& skeleton) noexcept {
    const float half = CharacterRig::kContactLength / 2.0F;
    float forward = 0.0F; // m, the ankle ahead of the hip
    float rise = 0.0F;    // m, the ankle above its planted height
    float pitch = 0.0F;   // radians, the sole from level, toe down
    if (u < kContact) {
        // Planted: the hips pass over the foot at the ground speed, so against the hips the
        // ankle moves back by the distance covered. The slope is the stride, exactly.
        forward = half - (CharacterRig::kStrideLength * u);
    } else {
        // The swing: from behind to ahead, lifted and toe down in the middle. A cubic that leaves
        // the ground and meets it again at the ground's own speed: the foot goes on trailing
        // after it lifts, and reaches past its landing point before it comes down.
        const float t = (u - kContact) / (1.0F - kContact);
        const float ease = (3.0F - (2.0F * t)) * t * t;                       // 0 to 1, flat ends
        const float speed = -CharacterRig::kStrideLength * (1.0F - kContact); // m per unit t
        const float arc = std::sin(math::kPi * t);
        forward = (half * ((2.0F * ease) - 1.0F)) + (speed * (t - ease));
        rise = CharacterRig::kFootLift * arc;
        pitch = CharacterRig::kToePitch * arc;
    }

    const LegAngles leg = solveLeg(math::length(skeleton.knee), math::length(skeleton.ankle),
                                   forward, hipHeight - CharacterRig::kAnkleHeight - rise);
    // solveLeg's angles are from straight down. The thigh hangs from the leaned pelvis, and the
    // foot from the shin: each joint gives back what its parents already turned.
    return {.thigh = leg.thigh - lean, .knee = leg.knee, .foot = pitch - (leg.thigh + leg.knee)};
}

/** The run cycle at `phase`, radians: the left foot lands at 0, the right one at pi. */
CharacterPose runPose(float phase, const CharacterSkeleton& skeleton) noexcept {
    // The hips ride low so a planted leg reaches its contact point, lowest in mid-stance and
    // highest in mid-flight: twice a cycle.
    const float midStance = math::kPi * kContact;
    const float lift =
        CharacterRig::kRideHeight - (CharacterRig::kBob * std::cos(2.0F * (phase - midStance)));
    const float hipHeight = CharacterRig::kRootHeight + lift;
    const float lean = CharacterRig::kPelvisLean;

    const float u = phase / math::kTau;
    SidePose left = legAt(u, hipHeight, lean, skeleton);
    SidePose right = legAt(u < 0.5F ? u + 0.5F : u - 0.5F, hipHeight, lean, skeleton);

    // The upper body turns against the legs. `counter` is 1 as the left foot leaves the ground,
    // its leg furthest back, and -1 half a cycle later with that leg furthest forward. Then the
    // left arm and shoulder are forward and back in turn, the right ones the other way.
    const float counter = std::cos(phase - (math::kTau * kContact));
    left.upperArm = -CharacterRig::kArmSwing * counter;
    right.upperArm = CharacterRig::kArmSwing * counter;
    for (SidePose* side : {&left, &right}) {
        side->armSpread = CharacterRig::kArmSpread;
        // The elbow closes as its arm comes forward and opens as it goes back.
        side->elbow = CharacterRig::kElbowBend + (kElbowFollow * side->upperArm);
    }

    return {
        .lift = lift,
        .pelvis = lean,
        .chest = CharacterRig::kChestLean,
        .twist = CharacterRig::kTwist * counter,
        .head = -(lean + CharacterRig::kChestLean), // against both leans: the gaze stays level
        .left = left,
        .right = right,
    };
}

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

LegAngles solveLeg(float thighLength, float shinLength, float forward, float down) noexcept {
    // The hip, the knee and the ankle are a triangle with two known sides. A point out of reach
    // shortens the third side to a straight leg; a point at the hip itself keeps it above zero.
    const float reach = std::clamp(std::hypot(forward, down), kMinReach, thighLength + shinLength);

    // The law of cosines, twice: the inner angle at the knee, and the angle at the hip between
    // the thigh and the line to the ankle. The clamps keep a float a hair outside [-1, 1] from
    // turning into NaN.
    const float atKnee = std::acos(
        std::clamp(((thighLength * thighLength) + (shinLength * shinLength) - (reach * reach)) /
                       (2.0F * thighLength * shinLength),
                   -1.0F, 1.0F));
    const float atHip = std::acos(
        std::clamp(((thighLength * thighLength) + (reach * reach) - (shinLength * shinLength)) /
                       (2.0F * thighLength * reach),
                   -1.0F, 1.0F));

    // The line to the ankle, from straight down and positive back. The knee points forward, so
    // the thigh is ahead of that line; a straight leg has an inner angle of pi and no bend.
    const float line = std::atan2(-forward, down);
    return {.thigh = line - atHip, .knee = math::kPi - atKnee};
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
    // Standing into the run by the run weight, then toward the jump pose, which is the rest
    // pose: every joint straight.
    const CharacterPose moving = lerp(CharacterPose{}, runPose(phase_, skeleton_), runWeight_);
    return lerp(moving, CharacterPose{}, jumpWeight_);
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

    // The run weight rises while the runner covers ground, in the air too, and falls when it
    // stands.
    if (distanceDelta > 0.0F) {
        runWeight_ = std::min(runWeight_ + (deltaTime * kPoseBlend), 1.0F);
    } else {
        runWeight_ = std::max(runWeight_ - (deltaTime * kPoseBlend), 0.0F);
    }
}

void CharacterRig::reset() noexcept {
    phase_ = 0.0F;
    jumpWeight_ = 0.0F;
    runWeight_ = 0.0F;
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

float CharacterRig::runWeight() const noexcept {
    return runWeight_;
}

CharacterRig::CharacterRig(const CharacterSkeleton& skeleton,
                           const std::array<AssetId, kPartCount>& meshes) noexcept
    : skeleton_{skeleton}, meshes_{meshes} {}

} // namespace game
