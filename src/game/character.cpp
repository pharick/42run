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
    "runner_shin",   "runner_foot",      "runner_thigh",   "runner_shin",      "runner_foot",
};

constexpr float kMinReach{1.0e-3F}; // m, the shortest hip-to-ankle line solveLeg accepts
/** How far the elbow closes with the arm's forward swing, as a share of the swing's angle. */
constexpr float kElbowFollow{0.3F};
/** The share of the cycle one foot is planted for. */
constexpr float kContact{CharacterRig::kContactLength / CharacterRig::kStrideLength};

/**
 * One leg's thigh, knee and foot for an ankle `forward` m ahead of the hip, `rise` m above its
 * standing height, with the sole pitched `pitch` radians toe down; the arm fields stay zero.
 * `hipHeight` is the hips above the feet point, m, and `lean` the pelvis' forward lean, radians,
 * which the leg hangs from.
 */
SidePose legTo(float forward, float rise, float pitch, float hipHeight, float lean,
               const CharacterSkeleton& skeleton) noexcept {
    const LegAngles leg = solveLeg(math::length(skeleton.knee), math::length(skeleton.ankle),
                                   forward, hipHeight - CharacterRig::kAnkleHeight - rise);
    // solveLeg's angles are from straight down. The thigh hangs from the leaned pelvis, and the
    // foot from the shin: each joint gives back what its parents already turned.
    return {.thigh = leg.thigh - lean, .knee = leg.knee, .foot = pitch - (leg.thigh + leg.knee)};
}

/** Where a leg has its foot, as legTo takes it. */
struct FootTarget {
    float forward; // m, the ankle ahead of the hip
    float rise;    // m, the sole above the feet point
    float pitch;   // radians, toe down
};

/** legTo backward: where the leg of `side` has its foot, under the same hips and lean. */
FootTarget footOf(const SidePose& side, float hipHeight, float lean,
                  const CharacterSkeleton& skeleton) noexcept {
    const float thigh = side.thigh + lean; // from straight down, positive back
    const float shin = thigh + side.knee;
    const float thighLength = math::length(skeleton.knee);
    const float shinLength = math::length(skeleton.ankle);
    const float down = (thighLength * std::cos(thigh)) + (shinLength * std::cos(shin));
    return {
        .forward = (-thighLength * std::sin(thigh)) - (shinLength * std::sin(shin)),
        .rise = hipHeight - CharacterRig::kAnkleHeight - down,
        .pitch = side.foot + shin,
    };
}

/** legTo for the run: `u` is the leg's place in the cycle in [0, 1), 0 as its foot lands. */
SidePose legAt(float u, float hipHeight, float lean, const CharacterSkeleton& skeleton) noexcept {
    const float half = CharacterRig::kContactLength / 2.0F;
    if (u < kContact) {
        // Planted: the hips pass over the foot at the ground speed, so against the hips the
        // ankle moves back by the distance covered. The slope is the stride, exactly.
        return legTo(half - (CharacterRig::kStrideLength * u), 0.0F, 0.0F, hipHeight, lean,
                     skeleton);
    }
    // The swing: from behind to ahead, lifted and toe down in the middle. A cubic that leaves
    // the ground and meets it again at the ground's own speed: the foot goes on trailing after
    // it lifts, and reaches past its landing point before it comes down.
    const float t = (u - kContact) / (1.0F - kContact);
    const float ease = math::smoothstep(t);
    const float speed = -CharacterRig::kStrideLength * (1.0F - kContact); // m per unit t
    const float arc = std::sin(math::kPi * t);
    return legTo((half * ((2.0F * ease) - 1.0F)) + (speed * (t - ease)),
                 CharacterRig::kFootLift * arc, CharacterRig::kToePitch * arc, hipHeight, lean,
                 skeleton);
}

/**
 * A moment of the jump as targets: where the hips and the feet are and how the body is held.
 * Three of them make the jump, blended by the vertical speed.
 */
struct AirKey {
    float lift;         // m, hips against kRootHeight
    float pelvis;       // radians, forward lean
    float chest;        // radians, forward lean on top
    float arms;         // radians, both upper arms; negative is forward and up
    float elbow;        // radians, negative bends
    float spread;       // radians, arms away from the body
    float forwardLeft;  // m, the left ankle ahead of the hip
    float riseLeft;     // m, the left sole above the feet point
    float forwardRight; // m
    float riseRight;    // m
    float pitch;        // radians, both soles toe down
};

/** Leaving the ground: the legs pushed straight, toes down, the arms thrown forward and up. */
constexpr AirKey kLaunch{
    .lift = 0.0F,
    .pelvis = math::radians(3.0F),
    .chest = math::radians(8.0F),
    .arms = math::radians(-50.0F),
    .elbow = math::radians(-60.0F),
    .spread = math::radians(12.0F),
    .forwardLeft = -0.05F,
    .riseLeft = 0.0F,
    .forwardRight = -0.15F,
    .riseRight = 0.03F,
    .pitch = math::radians(35.0F),
};
/** The apex: the knees drawn up, one ahead of the other, the arms out for balance. */
constexpr AirKey kTuck{
    .lift = -0.06F,
    .pelvis = math::radians(-5.0F),
    .chest = math::radians(12.0F),
    .arms = math::radians(-20.0F),
    .elbow = math::radians(-75.0F),
    .spread = math::radians(30.0F),
    .forwardLeft = 0.14F,
    .riseLeft = 0.24F,
    .forwardRight = 0.02F,
    .riseRight = 0.16F,
    .pitch = math::radians(20.0F),
};
/** Coming down: the legs reaching for the ground, a little bent to take it, the arms back. */
constexpr AirKey kReach{
    .lift = -0.02F,
    .pelvis = math::radians(6.0F),
    .chest = math::radians(10.0F),
    .arms = math::radians(20.0F),
    .elbow = math::radians(-45.0F),
    .spread = math::radians(18.0F),
    .forwardLeft = 0.10F,
    .riseLeft = 0.0F,
    .forwardRight = -0.04F,
    .riseRight = 0.02F,
    .pitch = 0.0F, // level: a raised toe would put the heel through the floor on landing
};

/** The pose of one jump key, with the hips `dip` m lower. */
CharacterPose airKeyPose(const AirKey& key, float dip, const CharacterSkeleton& skeleton) noexcept {
    const float lift = key.lift - dip;
    const float hipHeight = CharacterRig::kRootHeight + lift;
    SidePose left =
        legTo(key.forwardLeft, key.riseLeft, key.pitch, hipHeight, key.pelvis, skeleton);
    SidePose right =
        legTo(key.forwardRight, key.riseRight, key.pitch, hipHeight, key.pelvis, skeleton);
    for (SidePose* side : {&left, &right}) {
        side->upperArm = key.arms;
        side->armSpread = key.spread;
        side->elbow = key.elbow;
    }
    return {
        .lift = lift,
        .pelvis = key.pelvis,
        .chest = key.chest,
        .head = -(key.pelvis + key.chest), // against both leans: the gaze stays level
        .left = left,
        .right = right,
    };
}

/**
 * The jump at `rise`, the vertical speed over the take-off speed: the launch at 1, the tuck at
 * the apex, the reach at -1. The square keeps the tuck through the top of the arc and makes the
 * change of direction there smooth.
 */
CharacterPose airPose(float rise, float dip, const CharacterSkeleton& skeleton) noexcept {
    return lerp(airKeyPose(kTuck, dip, skeleton),
                airKeyPose(rise > 0.0F ? kLaunch : kReach, dip, skeleton), rise * rise);
}

/**
 * The run cycle at `phase`, radians: the left foot lands at 0, the right one at pi. The hips are
 * `dip` m lower, and a planted leg bends to stay on its spot.
 */
CharacterPose runPose(float phase, float dip, const CharacterSkeleton& skeleton) noexcept {
    // The hips ride low so a planted leg reaches its contact point, lowest in mid-stance and
    // highest in mid-flight: twice a cycle.
    const float midStance = math::kPi * kContact;
    const float lift = CharacterRig::kRideHeight -
                       (CharacterRig::kBob * std::cos(2.0F * (phase - midStance))) - dip;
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

/**
 * A moment of the fall as targets: how the body is held and where the feet are. The hips are not
 * in it: they follow one arc from the hit to the floor. Four of them make the fall, blended by
 * its clock.
 */
struct FallKey {
    float pelvis;    // radians, forward lean
    float chest;     // radians, forward lean on top
    float head;      // radians, nod down
    float arms;      // radians, both upper arms; negative is forward and up
    float elbow;     // radians, negative bends
    float spread;    // radians, arms away from the body
    float backLeft;  // m, the left ankle behind the feet point
    float riseLeft;  // m, the left sole above the feet point
    float backRight; // m
    float riseRight; // m
};

/**
 * The hit: the hips have stopped and the rest has not. The chest and the head go on, and the
 * forearms come up in front of the face. Nothing reaches far ahead: the obstacle is there.
 */
constexpr FallKey kImpact{
    .pelvis = math::radians(-4.0F),
    .chest = math::radians(16.0F),
    .head = math::radians(18.0F),
    .arms = math::radians(-40.0F),
    .elbow = math::radians(-105.0F),
    .spread = math::radians(18.0F),
    .backLeft = 0.0F,
    .riseLeft = 0.0F,
    .backRight = 0.22F,
    .riseRight = 0.05F,
};
/** Thrown back: the spine arched, the arms flung up and out, one foot off the floor. */
constexpr FallKey kRecoil{
    .pelvis = math::radians(-24.0F),
    .chest = math::radians(-14.0F),
    .head = math::radians(-12.0F),
    .arms = math::radians(-115.0F),
    .elbow = math::radians(-25.0F),
    .spread = math::radians(40.0F),
    .backLeft = 0.05F,
    .riseLeft = 0.0F,
    .backRight = 0.05F,
    .riseRight = 0.16F,
};
/** The seat meets the floor: rocked back, the knees up, the hands down behind to catch. */
constexpr FallKey kSeat{
    .pelvis = math::radians(-20.0F),
    .chest = math::radians(-20.0F),
    .head = math::radians(10.0F),
    .arms = math::radians(56.0F),
    .elbow = math::radians(-9.0F),
    .spread = math::radians(12.0F),
    .backLeft = CharacterRig::kFallFeet,
    .riseLeft = 0.0F,
    .backRight = CharacterRig::kFallFeet,
    .riseRight = 0.0F,
};
/**
 * At rest: the chest fallen forward over the knees, the head hanging, the arms draped outside
 * the legs with the hands by the shins. Nothing above the seat touches the floor, so the breath
 * can move all of it.
 */
constexpr FallKey kSlump{
    .pelvis = math::radians(-8.0F),
    .chest = math::radians(34.0F),
    .head = math::radians(30.0F),
    .arms = math::radians(-30.0F),
    .elbow = math::radians(-30.0F),
    .spread = math::radians(8.0F),
    .backLeft = CharacterRig::kFallFeet,
    .riseLeft = 0.0F,
    .backRight = CharacterRig::kFallFeet,
    .riseRight = 0.0F,
};

FallKey lerp(const FallKey& a, const FallKey& b, float t) noexcept {
    return {
        .pelvis = std::lerp(a.pelvis, b.pelvis, t),
        .chest = std::lerp(a.chest, b.chest, t),
        .head = std::lerp(a.head, b.head, t),
        .arms = std::lerp(a.arms, b.arms, t),
        .elbow = std::lerp(a.elbow, b.elbow, t),
        .spread = std::lerp(a.spread, b.spread, t),
        .backLeft = std::lerp(a.backLeft, b.backLeft, t),
        .riseLeft = std::lerp(a.riseLeft, b.riseLeft, t),
        .backRight = std::lerp(a.backRight, b.backRight, t),
        .riseRight = std::lerp(a.riseRight, b.riseRight, t),
    };
}

/**
 * The seated hips above the floor, m, for a pelvis leaned `lean` radians: its underside rests on
 * the floor, and on its rear edge when it tips back.
 */
float seatHeight(float lean) noexcept {
    return (CharacterRig::kSeatDepth * std::cos(lean)) +
           (CharacterRig::kSeatBack * std::sin(std::fabs(lean)));
}

/** The pose of one fall key with the hips `hipHeight` m above the feet point and `shift` behind. */
CharacterPose fallKeyPose(const FallKey& key, float hipHeight, float shift,
                          const CharacterSkeleton& skeleton) noexcept {
    // The feet are held where the key puts them on the floor, level, while the hips travel:
    // against the hips an ankle is ahead by what the hips have gone back past it.
    SidePose left =
        legTo(shift - key.backLeft, key.riseLeft, 0.0F, hipHeight, key.pelvis, skeleton);
    SidePose right =
        legTo(shift - key.backRight, key.riseRight, 0.0F, hipHeight, key.pelvis, skeleton);
    for (SidePose* side : {&left, &right}) {
        side->upperArm = key.arms;
        side->armSpread = key.spread;
        side->elbow = key.elbow;
    }
    return {
        .lift = hipHeight - CharacterRig::kRootHeight,
        .shift = shift,
        .pelvis = key.pelvis,
        .chest = key.chest,
        .head = key.head, // the gaze goes where the fall throws it
        .left = left,
        .right = right,
    };
}

/**
 * The fall at `time` seconds on its clock, from the joints `hit` it started with. Four beats:
 * the impact, the recoil, the seat and the slump.
 */
CharacterPose fallPose(float time, const CharacterPose& hit,
                       const CharacterSkeleton& skeleton) noexcept {
    if (time < CharacterRig::kImpactTime) {
        // The hit: from whatever the body was doing, fast at first and then held. The hips have
        // not moved back yet.
        const float left = 1.0F - (time / CharacterRig::kImpactTime);
        const float ease = 1.0F - (left * left);
        CharacterPose pose =
            lerp(hit, fallKeyPose(kImpact, CharacterRig::kImpactHips, 0.0F, skeleton), ease);

        // The legs are not mixed angle by angle: a leg half way between two bent poses is
        // longer than either, and would go through the floor. Each foot goes straight from
        // where the hit left it to where the key wants it, and its leg is solved again.
        const float hipHeight = CharacterRig::kRootHeight + pose.lift;
        const float hitHeight = CharacterRig::kRootHeight + hit.lift;
        const auto leg = [&](SidePose& side, const SidePose& from, float back, float rise) {
            const FootTarget foot = footOf(from, hitHeight, hit.pelvis, skeleton);
            const SidePose solved =
                legTo(std::lerp(foot.forward, -back, ease), std::lerp(foot.rise, rise, ease),
                      std::lerp(foot.pitch, 0.0F, ease), hipHeight, pose.pelvis, skeleton);
            side.thigh = solved.thigh;
            side.knee = solved.knee;
            side.foot = solved.foot;
        };
        leg(pose.left, hit.left, kImpact.backLeft, kImpact.riseLeft);
        leg(pose.right, hit.right, kImpact.backRight, kImpact.riseRight);
        return pose;
    }

    // How the body is held. The impact and the recoil are both extremes, so the way between
    // them starts and ends gently. The way down does not: the arms come down faster and faster
    // and stop on the floor. Then the chest and the head settle forward.
    FallKey key{};
    if (time < CharacterRig::kRecoilTime) {
        key = lerp(kImpact, kRecoil,
                   math::smoothstep((time - CharacterRig::kImpactTime) /
                                    (CharacterRig::kRecoilTime - CharacterRig::kImpactTime)));
    } else if (time < CharacterRig::kSeatTime) {
        const float down = (time - CharacterRig::kRecoilTime) /
                           (CharacterRig::kSeatTime - CharacterRig::kRecoilTime);
        key = lerp(kRecoil, kSeat, down * down);
    } else {
        key = lerp(kSeat, kSlump,
                   math::smoothstep((time - CharacterRig::kSeatTime) /
                                    (CharacterRig::kSlumpTime - CharacterRig::kSeatTime)));
    }

    // The hips are thrown off the obstacle and fall: back at a steady speed, down faster and
    // faster, like anything thrown. They meet the floor at full speed and stop there.
    const float travel = std::min((time - CharacterRig::kImpactTime) /
                                      (CharacterRig::kSeatTime - CharacterRig::kImpactTime),
                                  1.0F);
    float hipHeight = 0.0F;
    if (time < CharacterRig::kSeatTime) {
        hipHeight = std::lerp(CharacterRig::kImpactHips, seatHeight(kSeat.pelvis), travel * travel);
    } else {
        // Seated: the pelvis rests on the floor however it is tipped, after one small rebound
        // that rises and dies away.
        const float since = (time - CharacterRig::kSeatTime) * CharacterRig::kBounceRate;
        hipHeight =
            seatHeight(key.pelvis) + (CharacterRig::kSeatBounce * since * std::exp(1.0F - since));
    }
    return fallKeyPose(key, hipHeight, CharacterRig::kFallShift * travel, skeleton);
}

} // namespace

CharacterPose lerp(const CharacterPose& a, const CharacterPose& b, float t) noexcept {
    return {
        .lift = std::lerp(a.lift, b.lift, t),
        .shift = std::lerp(a.shift, b.shift, t),
        .pelvis = std::lerp(a.pelvis, b.pelvis, t),
        .chest = std::lerp(a.chest, b.chest, t),
        .twist = std::lerp(a.twist, b.twist, t),
        .roll = std::lerp(a.roll, b.roll, t),
        .head = std::lerp(a.head, b.head, t),
        .headRoll = std::lerp(a.headRoll, b.headRoll, t),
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
    // Standing into the run, then the run into the jump. Each weight moves at a steady rate
    // and goes through the S-curve, so a blend starts and ends gently.
    const float dip = dip_.value;
    CharacterPose pose =
        lerp(CharacterPose{}, runPose(phase_, dip, skeleton_), math::smoothstep(runWeight_));
    pose = lerp(pose, airPose(rise_, dip, skeleton_), math::smoothstep(jumpWeight_));

    if (crashed_) {
        // The fall takes the body over from the pose at the hit. Once it sits, the breath lies
        // on the slump, deep while the runner pants and shallower as it calms. Breathing in
        // lifts the chest and the shoulders; the arms give most of the chest's turn back, so
        // they hang and do not wave; the head gives some of it back a little late.
        pose = fallPose(fallTime_, hitPose_, skeleton_);
        const float seated = math::smoothstep((fallTime_ - kSeatTime) / (kSlumpTime - kSeatTime));
        const float calm = math::smoothstep((fallTime_ - kSeatTime) / kCalmTime);
        const float depth = seated * std::lerp(kPantChest, kBreathChest, calm);
        const float breath = depth * std::sin(breathPhase_);
        pose.chest -= breath;
        pose.head += kBreathHead * depth * std::sin(breathPhase_ - kBreathLag);
        for (SidePose* side : {&pose.left, &pose.right}) {
            side->upperArm += kBreathArm * breath;
            side->armSpread += kBreathShrug * breath;
        }
    }

    // The lean lies on top of every pose. The head's spring holds its lean in the world, and
    // the joint is that against the chest's: the head trails the chest into the lean and out.
    pose.roll = roll_.value;
    pose.headRoll = headRoll_.value - roll_.value;
    return pose;
}

void CharacterRig::update(float deltaTime, const CharacterMotion& motion) noexcept {
    const bool airborne = motion.state == PlayerState::Airborne;

    if (motion.crashed) {
        if (!crashed_) {
            hitPose_ = joints(); // before the flag: the pose the run or the jump left
            crashed_ = true;
        }
        // The fall's clock. A crash in the air waits in the recoil until the feet point is
        // down, so the seat lands on the floor and not above it.
        fallTime_ += deltaTime;
        if (airborne) {
            fallTime_ = std::min(fallTime_, kRecoilTime);
        }
        // The breath's clock: panting as the seat lands, calmer with every breath. The rate
        // changes, so the phase is added up step by step and never worked out from the time.
        // Only the part of the step after the seat counts, at the rate of its middle: then a
        // long step and many short ones add up to the same breath.
        const float seated = std::min(fallTime_ - kSeatTime, deltaTime);
        if (seated > 0.0F) {
            const float middle = fallTime_ - kSeatTime - (seated / 2.0F);
            const float calm = math::smoothstep(middle / kCalmTime);
            breathPhase_ += std::lerp(kPantRate, kBreathRate, calm) * seated;
            breathPhase_ = math::wrapTau(breathPhase_);
        }
        // The stride and the jump are over. What was still swinging comes to rest: the lean
        // lies on top of the fall as on every pose.
        airborne_ = airborne;
        dip_.update(0.0F, kDipRate, deltaTime);
        roll_.update(0.0F, kRollRate, deltaTime);
        headRoll_.update(roll_.value, kHeadRate, deltaTime);
        return;
    }
    if (crashed_) {
        crashed_ = false;
        fallTime_ = 0.0F;
        breathPhase_ = 0.0F;
    }

    // Update the walk cycle phase based on distance traveled when grounded
    if (!airborne) {
        phase_ += (motion.distance / kStrideLength) * math::kTau;
        phase_ = math::wrapTau(phase_);
    }

    // Update jump weight based on player state
    if (airborne) {
        jumpWeight_ = std::min(jumpWeight_ + (deltaTime * kPoseBlend), 1.0F);
        rise_ = std::clamp(motion.rise, -1.0F, 1.0F);
    } else {
        jumpWeight_ = std::max(jumpWeight_ - (deltaTime * kPoseBlend), 0.0F);
    }

    // The run weight rises while the runner covers ground, in the air too, and falls when it
    // stands.
    if (motion.distance > 0.0F) {
        runWeight_ = std::min(runWeight_ + (deltaTime * kPoseBlend), 1.0F);
    } else {
        runWeight_ = std::max(runWeight_ - (deltaTime * kPoseBlend), 0.0F);
    }

    // The hips dip as the feet leave the ground and again as they meet it: a push on the
    // spring each time, and the spring brings them back.
    if (airborne != airborne_) {
        dip_.kick(airborne ? kTakeoffDip : kLandingDip, kDipRate);
        airborne_ = airborne;
    }
    dip_.update(0.0F, kDipRate, deltaTime);

    // The chest leans into a lane change by the sideways speed, and the head follows the chest.
    const float lean = std::clamp(motion.lateralSpeed / kRollSpeed, -1.0F, 1.0F) * kMaxRoll;
    roll_.update(lean, kRollRate, deltaTime);
    headRoll_.update(roll_.value, kHeadRate, deltaTime);
}

void CharacterRig::reset() noexcept {
    phase_ = 0.0F;
    jumpWeight_ = 0.0F;
    runWeight_ = 0.0F;
    rise_ = 0.0F;
    airborne_ = false;
    crashed_ = false;
    fallTime_ = 0.0F;
    breathPhase_ = 0.0F;
    hitPose_ = {};
    dip_ = {};
    roll_ = {};
    headRoll_ = {};
}

std::array<math::Mat4, CharacterRig::kPartCount>
CharacterRig::pose(math::Vec3 feet, const CharacterPose& joints) const noexcept {
    std::array<math::Mat4, kPartCount> matrices{};

    // The meshes face +z and the run goes toward -z: the root turns around, and every joint
    // angle after it is in model space.
    const math::Vec3 hips = feet + math::Vec3(0.0F, kRootHeight + joints.lift, joints.shift);
    const math::Mat4 pelvis =
        math::translate(hips) * math::rotateY(math::kPi) * math::rotateX(joints.pelvis);
    // The chest leans sideways from the waist first, then twists and leans forward.
    const math::Mat4 chest = pelvis * math::translate(skeleton_.waist) *
                             math::rotateZ(joints.roll) * math::rotateY(joints.twist) *
                             math::rotateX(joints.chest);

    matrices[static_cast<std::size_t>(Part::Pelvis)] = pelvis;
    matrices[static_cast<std::size_t>(Part::Chest)] = chest;
    matrices[static_cast<std::size_t>(Part::Head)] = chest * math::translate(skeleton_.neck) *
                                                     math::rotateZ(joints.headRoll) *
                                                     math::rotateX(joints.head);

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

float CharacterRig::fallTime() const noexcept {
    return fallTime_;
}

float CharacterRig::breathPhase() const noexcept {
    return breathPhase_;
}

CharacterRig::CharacterRig(const CharacterSkeleton& skeleton,
                           const std::array<AssetId, kPartCount>& meshes) noexcept
    : skeleton_{skeleton}, meshes_{meshes} {}

} // namespace game
