// M3.4, M4.16: the kitten beside the runner - thirteen sockets from kit.txt, a pose as joint
// angles, the tree that turns a pose into eighteen part matrices, the stand, the sit and the
// gallop solved from where the paws are, the turn into a lane change and the tail on springs.
// Pure math, no GL; the real meshes are read to find where the fur meets the floor.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/rig/kitten.hpp"
#include "game/world/kit.hpp"
#include "support/alloc_counter.hpp"
#include "support/assets.hpp"
#include "support/capture_stderr.hpp"
#include "support/game_assets.hpp"
#include "support/rig.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

using game::Kit;
using game::KittenMotion;
using game::KittenPose;
using game::KittenRig;
using game::KittenSidePose;
using game::KittenSkeleton;
using rig::checkVec;
using rig::deg;
using rig::movedParts;
using rig::part;
using rig::partVertices;
using rig::pivot;
using rig::pointOf;
using rig::within;
using Part = game::KittenRig::Part;
using Matrices = std::array<math::Mat4, KittenRig::kPartCount>;

namespace {

constexpr float kTau = 2.0F * math::kPi;
constexpr float kDt = 1.0F / 60.0F;

// The kitten's sockets as assets/kit.txt declares them (tools/kit_kitten.py through kit.json).
constexpr KittenSkeleton kSkeleton{
    .waist = math::Vec3(0.0F, 0.035F, 0.075F),
    .hipLeft = math::Vec3(-0.05F, 0.0F, 0.0F),
    .hipRight = math::Vec3(0.05F, 0.0F, 0.0F),
    .tail = math::Vec3(0.0F, 0.05F, -0.08F),
    .neck = math::Vec3(0.0F, 0.08F, 0.12F),
    .shoulderLeft = math::Vec3(-0.044F, -0.035F, 0.105F),
    .shoulderRight = math::Vec3(0.044F, -0.035F, 0.105F),
    .elbow = math::Vec3(0.0F, -0.085F, 0.0F),
    .wrist = math::Vec3(0.0F, -0.095F, 0.0F),
    .knee = math::Vec3(0.0F, -0.09F, 0.0F),
    .hock = math::Vec3(0.0F, -0.085F, 0.0F),
    .tailMid = math::Vec3(0.0F, 0.1F, 0.0F),
    .tailTip = math::Vec3(0.0F, 0.09F, 0.0F),
};
// The middle of each paw's sole, in the paw's own space: straight under its pivot.
constexpr math::Vec3 kFrontSole{math::Vec3(0.0F, -KittenRig::kFrontPawHeight, 0.0F)};
constexpr math::Vec3 kHindSole{math::Vec3(0.0F, -KittenRig::kHindPawHeight, 0.0F)};
// The share of the gallop one paw is planted for.
constexpr float kContact = KittenRig::kContactLength / KittenRig::kStrideLength;

// The four paws: the part, the middle of its sole, and where in the cycle it lands.
struct Paw {
    Part part{Part::FrontPawLeft};
    math::Vec3 sole;
    float lands{0.0F};
    const char* name{""};
};
constexpr std::array<Paw, 4> kPaws{{
    {.part = Part::FrontPawLeft,
     .sole = kFrontSole,
     .lands = KittenRig::kLandFrontLeft,
     .name = "front left"},
    {.part = Part::FrontPawRight,
     .sole = kFrontSole,
     .lands = KittenRig::kLandFrontRight,
     .name = "front right"},
    {.part = Part::HindPawLeft,
     .sole = kHindSole,
     .lands = KittenRig::kLandHindLeft,
     .name = "hind left"},
    {.part = Part::HindPawRight,
     .sole = kHindSole,
     .lands = KittenRig::kLandHindRight,
     .name = "hind right"},
}};

// Every field of a pose in declaration order: twenty-three floats. A field added to either
// struct changes the size and stops the build here, before a test can forget it.
constexpr std::size_t kPoseFields = 23;
static_assert(sizeof(KittenSidePose) == 6 * sizeof(float));
static_assert(sizeof(KittenPose) == kPoseFields * sizeof(float));
std::array<float*, kPoseFields> pointersOf(KittenPose& p) {
    return {
        &p.lift,        &p.yaw,           &p.turn,           &p.hips,          &p.chest,
        &p.head,        &p.headYaw,       &p.tailSweep,      &p.tailBase,      &p.tailMid,
        &p.tailTip,     &p.left.upperArm, &p.left.forearm,   &p.left.frontPaw, &p.left.thigh,
        &p.left.shank,  &p.left.hindPaw,  &p.right.upperArm, &p.right.forearm, &p.right.frontPaw,
        &p.right.thigh, &p.right.shank,   &p.right.hindPaw};
}
std::array<float, kPoseFields> fieldsOf(KittenPose p) {
    std::array<float, kPoseFields> out{};
    const std::array<float*, kPoseFields> from = pointersOf(p);
    for (std::size_t i = 0; i < kPoseFields; ++i) {
        out.at(i) = *from.at(i);
    }
    return out;
}

// A pose with one field set and the rest at rest.
KittenPose with(float KittenPose::* field, float value) {
    KittenPose pose;
    pose.*field = value;
    return pose;
}
KittenPose withLeft(float KittenSidePose::* field, float value) {
    KittenPose pose;
    pose.left.*field = value;
    return pose;
}
KittenPose withRight(float KittenSidePose::* field, float value) {
    KittenPose pose;
    pose.right.*field = value;
    return pose;
}

// The reference poses of tools/blender_render.py (CAT_POSES), degrees there, radians here, with
// a turn, a head turn and a tail sweep added so every joint of the tree is in use.
KittenPose referencePose(std::string_view name) {
    KittenPose p;
    const auto both = [&p](float KittenSidePose::* field, float left, float right) {
        p.left.*field = deg(left);
        p.right.*field = deg(right);
    };
    if (name == "stand") {
        both(&KittenSidePose::thigh, -20.0F, -20.0F);
        both(&KittenSidePose::shank, 42.0F, 42.0F);
        both(&KittenSidePose::hindPaw, -22.0F, -22.0F);
        both(&KittenSidePose::upperArm, 16.0F, 16.0F);
        both(&KittenSidePose::forearm, -16.0F, -16.0F);
        p.head = deg(-6.0F);
        p.tailBase = deg(-30.0F);
        p.tailMid = deg(40.0F);
        p.tailTip = deg(55.0F);
        p.tailSweep = deg(8.0F);
    } else if (name == "sit") {
        p.lift = -0.13F;
        p.hips = deg(-45.0F);
        p.chest = deg(-2.0F);
        p.head = deg(42.0F);
        both(&KittenSidePose::thigh, -40.0F, -40.0F);
        both(&KittenSidePose::shank, 150.0F, 150.0F);
        both(&KittenSidePose::hindPaw, -65.0F, -65.0F);
        both(&KittenSidePose::upperArm, 45.0F, 45.0F);
        both(&KittenSidePose::frontPaw, 2.0F, 2.0F);
        p.tailBase = deg(-42.0F);
        p.tailMid = deg(-5.0F);
        p.tailTip = deg(25.0F);
    } else if (name == "gather") {
        p.lift = 0.02F;
        p.yaw = deg(15.0F);
        p.hips = deg(12.0F);
        p.chest = deg(22.0F);
        p.head = deg(-20.0F);
        p.headYaw = deg(-25.0F);
        both(&KittenSidePose::upperArm, 45.0F, 35.0F);
        both(&KittenSidePose::forearm, -30.0F, -30.0F);
        both(&KittenSidePose::frontPaw, 70.0F, 70.0F);
        both(&KittenSidePose::thigh, -62.0F, -50.0F);
        both(&KittenSidePose::shank, 75.0F, 75.0F);
        both(&KittenSidePose::hindPaw, -10.0F, -10.0F);
        p.tailBase = deg(-45.0F);
        p.tailMid = deg(25.0F);
        p.tailTip = deg(25.0F);
        p.tailSweep = deg(-20.0F);
    } else if (name == "reach") {
        p.yaw = deg(-10.0F);
        p.hips = deg(-6.0F);
        p.chest = deg(-6.0F);
        p.head = deg(10.0F);
        p.headYaw = deg(30.0F);
        both(&KittenSidePose::upperArm, -62.0F, -48.0F);
        both(&KittenSidePose::forearm, -8.0F, -8.0F);
        both(&KittenSidePose::frontPaw, -10.0F, -10.0F);
        both(&KittenSidePose::thigh, 55.0F, 45.0F);
        both(&KittenSidePose::shank, 15.0F, 15.0F);
        both(&KittenSidePose::hindPaw, 25.0F, 25.0F);
        p.tailBase = deg(-70.0F);
        p.tailMid = deg(10.0F);
        p.tailTip = deg(15.0F);
        p.tailSweep = deg(12.0F);
    }
    return p;
}

// The twelve part assets with their sockets. rig::kitText puts a filler first, so that no part
// sits at kit position 0 by luck: crate 0, hips 1, chest 2, head 3, upper arm 4, forearm 5,
// front paw 6, thigh 7, shank 8, hind paw 9, tail base 10, tail mid 11, tail tip 12.
constexpr std::array<rig::AssetLines, 12> kKittenAssets{{
    {.name = "kitten_hips",
     .sockets = "attach kitten_hips waist 0 0.035 0.075\n"
                "attach kitten_hips hip_l -0.05 0 0\n"
                "attach kitten_hips hip_r 0.05 0 0\n"
                "attach kitten_hips tail 0 0.05 -0.08\n"},
    {.name = "kitten_chest",
     .sockets = "attach kitten_chest neck 0 0.08 0.12\n"
                "attach kitten_chest shoulder_l -0.044 -0.035 0.105\n"
                "attach kitten_chest shoulder_r 0.044 -0.035 0.105\n"},
    {.name = "kitten_head", .sockets = ""},
    {.name = "kitten_upper_arm", .sockets = "attach kitten_upper_arm elbow 0 -0.085 0\n"},
    {.name = "kitten_forearm", .sockets = "attach kitten_forearm wrist 0 -0.095 0\n"},
    {.name = "kitten_front_paw", .sockets = ""},
    {.name = "kitten_thigh", .sockets = "attach kitten_thigh knee 0 -0.09 0\n"},
    {.name = "kitten_shank", .sockets = "attach kitten_shank hock 0 -0.085 0\n"},
    {.name = "kitten_hind_paw", .sockets = ""},
    {.name = "kitten_tail_base", .sockets = "attach kitten_tail_base mid 0 0.1 0\n"},
    {.name = "kitten_tail_mid", .sockets = "attach kitten_tail_mid tip 0 0.09 0\n"},
    {.name = "kitten_tail_tip", .sockets = ""},
}};

// The smallest kit a kitten can be built from. `withoutSocket` drops the attach line that holds
// that text, `withoutAsset` a whole asset with its sockets.
std::string rigKitText(std::string_view withoutSocket = "", std::string_view withoutAsset = "") {
    return rig::kitText(kKittenAssets, withoutSocket, withoutAsset);
}

// A rig over kSkeleton, built the only way there is: KittenRig::create on a kit. No model file
// is opened, so the models need not exist.
KittenRig makeRig() {
    return rig::make<KittenRig>(rigKitText());
}

// A rig in the gallop: the run weight at 1, the tail streamed and settled, the phase all but 0
// (the left front paw landing). The player stands where the kitten's lane already is.
KittenRig gallopingRig() {
    KittenRig rig = makeRig();
    rig.update(1.0F, {.distance = 1.0e-6F});
    rig.update(1.0F, {.distance = 1.0e-6F});
    return rig;
}

// A galloping rig `cycles` of a cycle on: no time passes, so only the phase moves.
KittenRig gallopingAt(float cycles) {
    KittenRig rig = gallopingRig();
    rig.update(0.0F, {.distance = KittenRig::kStrideLength * cycles});
    return rig;
}

// The kitten's real meshes, as the vertices of each part: where the fur is, not only the
// joints.
using Fur = rig::Vertices<KittenRig>;

// The shipped kit's kitten and its fur. Read once: twelve OBJ files.
struct RealKitten {
    KittenRig rig;
    Fur fur;
};
const RealKitten& realKitten() {
    static const RealKitten kitten = [] {
        Kit kit;
        if (!assets::loadKit(kit, assets::kitPath())) {
            std::abort();
        }
        const std::optional<KittenRig> rig = KittenRig::create(kit);
        if (!rig) {
            std::abort();
        }
        return RealKitten{.rig = *rig, .fur = partVertices(*rig, kit, assets::root())};
    }();
    return kitten;
}

// Each part with the part it hangs from and the socket between them. The hips are the root.
struct Bone {
    Part child{Part::Hips};
    Part parent{Part::Hips};
    math::Vec3 socket;
};
constexpr std::array<Bone, 17> kBones{{
    {.child = Part::Chest, .parent = Part::Hips, .socket = kSkeleton.waist},
    {.child = Part::Head, .parent = Part::Chest, .socket = kSkeleton.neck},
    {.child = Part::UpperArmLeft, .parent = Part::Chest, .socket = kSkeleton.shoulderLeft},
    {.child = Part::ForearmLeft, .parent = Part::UpperArmLeft, .socket = kSkeleton.elbow},
    {.child = Part::FrontPawLeft, .parent = Part::ForearmLeft, .socket = kSkeleton.wrist},
    {.child = Part::UpperArmRight, .parent = Part::Chest, .socket = kSkeleton.shoulderRight},
    {.child = Part::ForearmRight, .parent = Part::UpperArmRight, .socket = kSkeleton.elbow},
    {.child = Part::FrontPawRight, .parent = Part::ForearmRight, .socket = kSkeleton.wrist},
    {.child = Part::ThighLeft, .parent = Part::Hips, .socket = kSkeleton.hipLeft},
    {.child = Part::ShankLeft, .parent = Part::ThighLeft, .socket = kSkeleton.knee},
    {.child = Part::HindPawLeft, .parent = Part::ShankLeft, .socket = kSkeleton.hock},
    {.child = Part::ThighRight, .parent = Part::Hips, .socket = kSkeleton.hipRight},
    {.child = Part::ShankRight, .parent = Part::ThighRight, .socket = kSkeleton.knee},
    {.child = Part::HindPawRight, .parent = Part::ShankRight, .socket = kSkeleton.hock},
    {.child = Part::TailBase, .parent = Part::Hips, .socket = kSkeleton.tail},
    {.child = Part::TailMid, .parent = Part::TailBase, .socket = kSkeleton.tailMid},
    {.child = Part::TailTip, .parent = Part::TailMid, .socket = kSkeleton.tailTip},
}};

} // namespace

// ------------------------------------------------------------------ KittenRig::create
TEST_CASE("KittenRig::create resolves the sockets and the eighteen part meshes from the kit",
          "[game][kitten][assets]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("the part meshes are the kit positions, indexed by Part; left and right share one") {
        STATIC_CHECK(KittenRig::kPartCount == 18);
        REQUIRE(assets::loadKit(kit, tmp.write("rig.txt", rigKitText())));
        const std::optional<KittenRig> rig = KittenRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const auto meshOf = [&](Part p) {
                return rig->meshes().at(static_cast<std::size_t>(p));
            };
            CHECK(meshOf(Part::Hips) == 1);
            CHECK(meshOf(Part::Chest) == 2);
            CHECK(meshOf(Part::Head) == 3);
            CHECK(meshOf(Part::UpperArmLeft) == 4);
            CHECK(meshOf(Part::ForearmLeft) == 5);
            CHECK(meshOf(Part::FrontPawLeft) == 6);
            CHECK(meshOf(Part::UpperArmRight) == 4);
            CHECK(meshOf(Part::ForearmRight) == 5);
            CHECK(meshOf(Part::FrontPawRight) == 6);
            CHECK(meshOf(Part::ThighLeft) == 7);
            CHECK(meshOf(Part::ShankLeft) == 8);
            CHECK(meshOf(Part::HindPawLeft) == 9);
            CHECK(meshOf(Part::ThighRight) == 7);
            CHECK(meshOf(Part::ShankRight) == 8);
            CHECK(meshOf(Part::HindPawRight) == 9);
            CHECK(meshOf(Part::TailBase) == 10);
            CHECK(meshOf(Part::TailMid) == 11);
            CHECK(meshOf(Part::TailTip) == 12);
        }
    }
    SECTION("a missing socket: nullopt and one line that names it") {
        REQUIRE(assets::loadKit(kit, tmp.write("hockless.txt", rigKitText(" hock "))));
        CHECK_FALSE(KittenRig::create(kit).has_value());
        // fromKit's line, and nothing added to it.
        CHECK(capture.str() == "game: kitten_shank has no 'hock' attach line\n");
    }
    SECTION("a missing part asset: nullopt and the reason names it") {
        REQUIRE(assets::loadKit(kit, tmp.write("tipless.txt", rigKitText("", "kitten_tail_tip"))));
        CHECK_FALSE(KittenRig::create(kit).has_value());
        // Kit::resolve's line, and nothing added to it.
        CHECK(capture.str() == "game: kit has no asset called 'kitten_tail_tip' for the kitten\n");
    }
    SECTION("the real kit builds a rig of twelve meshes") {
        REQUIRE(assets::loadKit(kit, assets::kitPath()));
        const std::optional<KittenRig> rig = KittenRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const game::KitAsset* hips = kit.find("kitten_hips");
            REQUIRE(hips != nullptr);
            CHECK(rig->meshes().at(static_cast<std::size_t>(Part::Hips)) ==
                  (hips != nullptr ? hips->index : 0));
            const std::set<game::AssetId> distinct(rig->meshes().begin(), rig->meshes().end());
            CHECK(distinct.size() == 12);
        }
    }
}

// ------------------------------------------------------------------ KittenSkeleton
TEST_CASE("KittenSkeleton::fromKit reads the thirteen sockets of the kitten",
          "[game][kitten][assets]") {
    Kit kit;
    CaptureStderr capture;
    REQUIRE(assets::loadKit(kit, assets::kitPath()));

    const std::optional<KittenSkeleton> loaded = KittenSkeleton::fromKit(kit);
    REQUIRE(loaded.has_value());
    const KittenSkeleton skeleton =
        loaded.value_or(KittenSkeleton{}); // value_or: tidy cannot see REQUIRE
    CHECK(skeleton.waist == kSkeleton.waist);
    CHECK(skeleton.hipLeft == kSkeleton.hipLeft);
    CHECK(skeleton.hipRight == kSkeleton.hipRight);
    CHECK(skeleton.tail == kSkeleton.tail);
    CHECK(skeleton.neck == kSkeleton.neck);
    CHECK(skeleton.shoulderLeft == kSkeleton.shoulderLeft);
    CHECK(skeleton.shoulderRight == kSkeleton.shoulderRight);
    CHECK(skeleton.elbow == kSkeleton.elbow);
    CHECK(skeleton.wrist == kSkeleton.wrist);
    CHECK(skeleton.knee == kSkeleton.knee);
    CHECK(skeleton.hock == kSkeleton.hock);
    CHECK(skeleton.tailMid == kSkeleton.tailMid);
    CHECK(skeleton.tailTip == kSkeleton.tailTip);
    CHECK(capture.str().empty()); // silent on success

    SECTION("left is -x in model space, and the pairs mirror exactly") {
        CHECK(skeleton.shoulderLeft.x == -skeleton.shoulderRight.x);
        CHECK(skeleton.hipLeft.x == -skeleton.hipRight.x);
        CHECK(skeleton.shoulderLeft.x < 0.0F);
        // The hips' pitch must leave the hip joints where they are: they sit on its axis.
        CHECK(skeleton.hipLeft.y == 0.0F);
        CHECK(skeleton.hipLeft.z == 0.0F);
    }
    SECTION("both pairs of legs add up to the root height: straight, all four paws stand") {
        const game::KitAsset* front = kit.find("kitten_front_paw");
        const game::KitAsset* hind = kit.find("kitten_hind_paw");
        REQUIRE(front != nullptr);
        REQUIRE(hind != nullptr);
        // The rig's two paw heights are the meshes' own: pivot to the lowest point of the sole.
        CHECK_THAT(front != nullptr ? -front->boundsMin.y : 0.0F,
                   within(KittenRig::kFrontPawHeight, 1e-4));
        CHECK_THAT(hind != nullptr ? -hind->boundsMin.y : 0.0F,
                   within(KittenRig::kHindPawHeight, 1e-4));
        // Hip to knee to hock to sole.
        CHECK_THAT(-(skeleton.knee.y + skeleton.hock.y) + KittenRig::kHindPawHeight,
                   within(KittenRig::kRootHeight, 1e-4));
        // Up the spine to the shoulder, then shoulder to elbow to wrist to sole.
        CHECK_THAT(
            -(skeleton.elbow.y + skeleton.wrist.y) + KittenRig::kFrontPawHeight,
            within(KittenRig::kRootHeight + skeleton.waist.y + skeleton.shoulderLeft.y, 1e-4));
    }
}

TEST_CASE("KittenSkeleton::fromKit names each socket that is missing", "[game][kitten]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("a kit that was never loaded: all thirteen, one line each, in the struct's order") {
        CHECK_FALSE(KittenSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == "game: kitten_hips has no 'waist' attach line\n"
                               "game: kitten_hips has no 'hip_l' attach line\n"
                               "game: kitten_hips has no 'hip_r' attach line\n"
                               "game: kitten_hips has no 'tail' attach line\n"
                               "game: kitten_chest has no 'neck' attach line\n"
                               "game: kitten_chest has no 'shoulder_l' attach line\n"
                               "game: kitten_chest has no 'shoulder_r' attach line\n"
                               "game: kitten_upper_arm has no 'elbow' attach line\n"
                               "game: kitten_forearm has no 'wrist' attach line\n"
                               "game: kitten_thigh has no 'knee' attach line\n"
                               "game: kitten_shank has no 'hock' attach line\n"
                               "game: kitten_tail_base has no 'mid' attach line\n"
                               "game: kitten_tail_mid has no 'tip' attach line\n");
    }
    SECTION("each socket alone") {
        const auto [dropped, message] = GENERATE(table<std::string_view, std::string_view>({
            {" waist ", "game: kitten_hips has no 'waist' attach line\n"},
            {" hip_l ", "game: kitten_hips has no 'hip_l' attach line\n"},
            {" hip_r ", "game: kitten_hips has no 'hip_r' attach line\n"},
            {" tail ", "game: kitten_hips has no 'tail' attach line\n"},
            {" neck ", "game: kitten_chest has no 'neck' attach line\n"},
            {" shoulder_l ", "game: kitten_chest has no 'shoulder_l' attach line\n"},
            {" shoulder_r ", "game: kitten_chest has no 'shoulder_r' attach line\n"},
            {" elbow ", "game: kitten_upper_arm has no 'elbow' attach line\n"},
            {" wrist ", "game: kitten_forearm has no 'wrist' attach line\n"},
            {" knee ", "game: kitten_thigh has no 'knee' attach line\n"},
            {" hock ", "game: kitten_shank has no 'hock' attach line\n"},
            {" mid ", "game: kitten_tail_base has no 'mid' attach line\n"},
            {" tip ", "game: kitten_tail_mid has no 'tip' attach line\n"},
        }));
        REQUIRE(assets::loadKit(kit, tmp.write("one.txt", rigKitText(dropped))));
        CHECK_FALSE(KittenSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == message);
    }
    SECTION("all thirteen: the skeleton, and silence") {
        REQUIRE(assets::loadKit(kit, tmp.write("all.txt", rigKitText())));
        const std::optional<KittenSkeleton> s = KittenSkeleton::fromKit(kit);
        REQUIRE(s.has_value());
        CHECK(s.value_or(KittenSkeleton{}).hock == kSkeleton.hock);
        CHECK(s.value_or(KittenSkeleton{}).tailTip == kSkeleton.tailTip);
        CHECK(capture.str().empty());
    }
}

// ------------------------------------------------------------------ poses as data
TEST_CASE("lerp blends every field of a kitten's pose", "[game][kitten]") {
    KittenPose a;
    KittenPose b;
    const std::array<float*, kPoseFields> fa = pointersOf(a);
    const std::array<float*, kPoseFields> fb = pointersOf(b);
    for (std::size_t i = 0; i < kPoseFields; ++i) {
        *fa.at(i) = 0.1F * static_cast<float>(i + 1);
        *fb.at(i) = -1.0F - (0.25F * static_cast<float>(i));
    }
    const std::array<float, kPoseFields> from = fieldsOf(a);
    const std::array<float, kPoseFields> to = fieldsOf(b);

    CHECK(fieldsOf(lerp(a, b, 0.0F)) == from);
    CHECK(fieldsOf(lerp(a, b, 1.0F)) == to);
    for (const float t : {0.25F, 0.5F, 0.9F}) {
        const std::array<float, kPoseFields> mid = fieldsOf(lerp(a, b, t));
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i << " at t = " << t);
            CHECK_THAT(mid.at(i), within(from.at(i) + ((to.at(i) - from.at(i)) * t)));
        }
    }
    CHECK(fieldsOf(KittenPose{}) == std::array<float, kPoseFields>{});
}

// ------------------------------------------------------------------ the all-zero pose
TEST_CASE("The all-zero pose stands on four straight legs with the tail straight up",
          "[game][kitten][assets]") {
    KittenRig rig = makeRig();
    rig.reset(2.0F); // the player in the right lane
    const float floorY = 0.5F;
    const float z = -30.0F;
    const Matrices m = rig.pose(floorY, z, KittenPose{});
    const math::Vec3 hips(2.0F + KittenRig::kOffsetX, floorY + KittenRig::kRootHeight, z);

    SECTION("the hips are over x() at the root height, facing -z") {
        CHECK_THAT(rig.x(), within(2.0F + KittenRig::kOffsetX));
        checkVec(pivot(m, Part::Hips), hips);
        checkVec(math::transformDirection(part(m, Part::Hips), math::Vec3(0.0F, 0.0F, 1.0F)),
                 math::Vec3(0.0F, 0.0F, -1.0F));
        checkVec(math::transformDirection(part(m, Part::Hips), math::Vec3(0.0F, 1.0F, 0.0F)),
                 math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("the spine runs down the track: chest ahead of the hips, head ahead of the chest") {
        // The turn mirrors x and z: the model's +z, the head end, is the world's -z.
        const math::Vec3 chest = hips + math::Vec3(0.0F, 0.035F, -0.075F);
        checkVec(pivot(m, Part::Chest), chest);
        checkVec(pivot(m, Part::Head), chest + math::Vec3(0.0F, 0.08F, -0.12F));
    }
    SECTION("all four paws stand on the floor, each straight under its joint") {
        const math::Vec3 shoulderL = hips + math::Vec3(0.044F, 0.0F, -0.18F);
        const math::Vec3 shoulderR = hips + math::Vec3(-0.044F, 0.0F, -0.18F);
        checkVec(pivot(m, Part::UpperArmLeft), shoulderL);
        checkVec(pivot(m, Part::UpperArmRight), shoulderR);
        checkVec(pivot(m, Part::ThighLeft), hips + math::Vec3(0.05F, 0.0F, 0.0F));
        checkVec(pivot(m, Part::ThighRight), hips + math::Vec3(-0.05F, 0.0F, 0.0F));
        checkVec(pointOf(m, Part::FrontPawLeft, kFrontSole),
                 math::Vec3(shoulderL.x, floorY, shoulderL.z));
        checkVec(pointOf(m, Part::FrontPawRight, kFrontSole),
                 math::Vec3(shoulderR.x, floorY, shoulderR.z));
        checkVec(pointOf(m, Part::HindPawLeft, kHindSole),
                 math::Vec3(hips.x + 0.05F, floorY, hips.z));
        checkVec(pointOf(m, Part::HindPawRight, kHindSole),
                 math::Vec3(hips.x - 0.05F, floorY, hips.z));
    }
    SECTION("the tail stands straight up behind the hips") {
        const math::Vec3 base = hips + math::Vec3(0.0F, 0.05F, 0.08F);
        checkVec(pivot(m, Part::TailBase), base);
        checkVec(pivot(m, Part::TailMid), base + math::Vec3(0.0F, 0.1F, 0.0F));
        checkVec(pivot(m, Part::TailTip), base + math::Vec3(0.0F, 0.19F, 0.0F));
    }
    SECTION("the real meshes: the lowest of the fur is the floor, within a centimetre") {
        // The done-when of M4.16a.
        const RealKitten& real = realKitten();
        const Matrices posed = real.rig.pose(floorY, z, KittenPose{});
        CHECK_THAT(real.fur.lowest(posed), within(floorY, 0.01));
        for (const Paw& paw : kPaws) {
            INFO(paw.name);
            CHECK_THAT(real.fur.lowestOf(posed, paw.part), within(floorY, 2e-3));
        }
    }
}

// ------------------------------------------------------------------ the tree
TEST_CASE("Every kitten pose keeps the joints closed and the parts rigid", "[game][kitten]") {
    const KittenRig rig = makeRig();
    const std::string_view name = GENERATE("rest", "stand", "sit", "gather", "reach");
    INFO("pose: " << name);
    const KittenPose joints = referencePose(name);
    const Matrices m = rig.pose(0.25F, -77.0F, joints);

    SECTION("a child's pivot sits on its parent's socket, whatever the angles") {
        for (const Bone& bone : kBones) {
            INFO("part " << static_cast<int>(bone.child));
            checkVec(pivot(m, bone.child), pointOf(m, bone.parent, bone.socket), 1e-4);
        }
    }
    SECTION("every part is a rigid transform, and none is mirrored") {
        for (std::size_t i = 0; i < KittenRig::kPartCount; ++i) {
            INFO("part " << i);
            const math::Mat4& p = m.at(i);
            const math::Vec3 x = math::transformDirection(p, math::Vec3(1.0F, 0.0F, 0.0F));
            const math::Vec3 y = math::transformDirection(p, math::Vec3(0.0F, 1.0F, 0.0F));
            const math::Vec3 zAxis = math::transformDirection(p, math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(math::dot(x, x), within(1.0));
            CHECK_THAT(math::dot(y, y), within(1.0));
            CHECK_THAT(math::dot(zAxis, zAxis), within(1.0));
            CHECK_THAT(math::dot(x, y), within(0.0));
            CHECK_THAT(math::dot(y, zAxis), within(0.0));
            CHECK_THAT(math::dot(math::cross(x, y), zAxis), within(1.0));
            CHECK(p.at(3, 3) == 1.0F);
        }
    }
    SECTION("the hip joints are at x(), the floor plus the root height plus the lift") {
        checkVec(pivot(m, Part::Hips),
                 math::Vec3(rig.x(), 0.25F + KittenRig::kRootHeight + joints.lift, -77.0F));
    }
}

TEST_CASE("Each of the kitten's joints turns the way its comment says", "[game][kitten]") {
    // The kitten faces -z: forward is -z, backward +z, and its right is +x.
    KittenRig rig = makeRig();
    rig.reset(-KittenRig::kOffsetX); // the kitten at x = 0
    const Matrices rest = rig.pose(0.0F, 0.0F, KittenPose{});
    const float angle = deg(30.0F);
    const auto posed = [&](const KittenPose& joints) { return rig.pose(0.0F, 0.0F, joints); };

    SECTION("thigh: positive swings the hind leg back; shank: positive folds it further back") {
        const Matrices swung = posed(withLeft(&KittenSidePose::thigh, angle));
        checkVec(pivot(swung, Part::ShankLeft) - pivot(swung, Part::ThighLeft),
                 math::Vec3(0.0F, -0.09F * std::cos(angle), 0.09F * std::sin(angle)));
        const Matrices bent = posed(withRight(&KittenSidePose::shank, deg(90.0F)));
        checkVec(pivot(bent, Part::HindPawRight) - pivot(bent, Part::ShankRight),
                 math::Vec3(0.0F, 0.0F, 0.085F));
    }
    SECTION("upper arm: positive swings the front leg back; forearm: negative bends it forward") {
        const Matrices swung = posed(withRight(&KittenSidePose::upperArm, angle));
        checkVec(pivot(swung, Part::ForearmRight) - pivot(swung, Part::UpperArmRight),
                 math::Vec3(0.0F, -0.085F * std::cos(angle), 0.085F * std::sin(angle)));
        const Matrices bent = posed(withLeft(&KittenSidePose::forearm, deg(-90.0F)));
        checkVec(pivot(bent, Part::FrontPawLeft) - pivot(bent, Part::ForearmLeft),
                 math::Vec3(0.0F, 0.0F, -0.095F));
    }
    SECTION("paws: positive points the toes down") {
        const math::Vec3 toe(0.0F, 0.0F, 0.04F); // ahead of the pivot, in the paw's own space
        const Matrices front = posed(withLeft(&KittenSidePose::frontPaw, angle));
        CHECK(pointOf(front, Part::FrontPawLeft, toe).y <
              pointOf(rest, Part::FrontPawLeft, toe).y - 0.01F);
        const Matrices hind = posed(withRight(&KittenSidePose::hindPaw, angle));
        CHECK(pointOf(hind, Part::HindPawRight, toe).y <
              pointOf(rest, Part::HindPawRight, toe).y - 0.01F);
    }
    SECTION("hips: positive pitches the nose down, about the hip joints") {
        const Matrices m = posed(with(&KittenPose::hips, angle));
        CHECK(pivot(m, Part::Hips) == pivot(rest, Part::Hips));
        CHECK(pivot(m, Part::ThighLeft) == pivot(rest, Part::ThighLeft)); // the joints stay
        CHECK(pivot(m, Part::Chest).y < pivot(rest, Part::Chest).y - 0.02F);
        CHECK(pivot(m, Part::TailBase).y > pivot(rest, Part::TailBase).y + 0.02F); // rump up
    }
    SECTION("chest: positive pitches it nose down about the waist, and the hips stay") {
        const Matrices m = posed(with(&KittenPose::chest, angle));
        CHECK(pivot(m, Part::Chest) == pivot(rest, Part::Chest));
        CHECK(pivot(m, Part::Head).y < pivot(rest, Part::Head).y - 0.03F);
        CHECK(pivot(m, Part::UpperArmLeft).y < pivot(rest, Part::UpperArmLeft).y - 0.03F);
    }
    SECTION("head: positive nods down; head yaw: positive turns it toward +x") {
        const math::Vec3 nose(0.0F, 0.0F, 1.0F);
        checkVec(
            math::transformDirection(part(posed(with(&KittenPose::head, angle)), Part::Head), nose),
            math::Vec3(0.0F, -std::sin(angle), -std::cos(angle)));
        checkVec(math::transformDirection(
                     part(posed(with(&KittenPose::headYaw, angle)), Part::Head), nose),
                 math::Vec3(std::sin(angle), 0.0F, -std::cos(angle)));
    }
    SECTION("yaw: positive turns the whole body toward +x, about the hip joints") {
        const Matrices m = posed(with(&KittenPose::yaw, angle));
        CHECK(pivot(m, Part::Hips) == pivot(rest, Part::Hips));
        checkVec(math::transformDirection(part(m, Part::Hips), math::Vec3(0.0F, 0.0F, 1.0F)),
                 math::Vec3(std::sin(angle), 0.0F, -std::cos(angle)));
        CHECK(pivot(m, Part::Head).x > 0.05F);    // the head swings to the right
        CHECK(pivot(m, Part::TailBase).x < 0.0F); // and the rump to the left
    }
    SECTION("tail: each link tips forward over the back with positive angles") {
        const Matrices base = posed(with(&KittenPose::tailBase, angle));
        checkVec(pivot(base, Part::TailMid) - pivot(base, Part::TailBase),
                 math::Vec3(0.0F, 0.1F * std::cos(angle), -0.1F * std::sin(angle)));
        const Matrices mid = posed(with(&KittenPose::tailMid, angle));
        checkVec(pivot(mid, Part::TailTip) - pivot(mid, Part::TailMid),
                 math::Vec3(0.0F, 0.09F * std::cos(angle), -0.09F * std::sin(angle)));
        CHECK(pivot(mid, Part::TailMid) == pivot(rest, Part::TailMid));
    }
    SECTION("tail sweep: positive carries the tail toward +x, from its root") {
        const Matrices m = posed(with(&KittenPose::tailSweep, angle));
        checkVec(pivot(m, Part::TailMid) - pivot(m, Part::TailBase),
                 math::Vec3(0.1F * std::sin(angle), 0.1F * std::cos(angle), 0.0F));
        CHECK(pivot(m, Part::TailBase) == pivot(rest, Part::TailBase));
    }
    SECTION("sweep first, then the links: a swept tail still curls over its own back") {
        KittenPose joints;
        joints.tailSweep = deg(90.0F);
        joints.tailBase = angle;
        // Swept flat to the right, the link's own forward tip is still along the track.
        const Matrices m = posed(joints);
        const math::Vec3 link = pivot(m, Part::TailMid) - pivot(m, Part::TailBase);
        CHECK_THAT(link.z, within(-0.1F * std::sin(angle)));
        CHECK_THAT(link.x, within(0.1F * std::cos(angle)));
    }
    SECTION("lift raises the hips and everything with them") {
        const Matrices m = posed(with(&KittenPose::lift, 0.05F));
        for (std::size_t i = 0; i < KittenRig::kPartCount; ++i) {
            const auto p = static_cast<Part>(i);
            checkVec(pivot(m, p), pivot(rest, p) + math::Vec3(0.0F, 0.05F, 0.0F));
        }
    }
}

TEST_CASE("A kitten's joint moves the parts below it and no other", "[game][kitten]") {
    const KittenRig rig = makeRig();
    const Matrices rest = rig.pose(0.0F, 0.0F, KittenPose{});
    const float angle = deg(20.0F);
    using Parts = std::set<Part>;
    const Parts armL{Part::UpperArmLeft, Part::ForearmLeft, Part::FrontPawLeft};
    const Parts armR{Part::UpperArmRight, Part::ForearmRight, Part::FrontPawRight};
    const Parts tail{Part::TailBase, Part::TailMid, Part::TailTip};
    const auto moved = [&](const KittenPose& joints) {
        return movedParts<Part>(rest, rig.pose(0.0F, 0.0F, joints));
    };

    SECTION("the legs") {
        CHECK(moved(withLeft(&KittenSidePose::upperArm, angle)) == armL);
        CHECK(moved(withLeft(&KittenSidePose::forearm, angle)) ==
              Parts{Part::ForearmLeft, Part::FrontPawLeft});
        CHECK(moved(withLeft(&KittenSidePose::frontPaw, angle)) == Parts{Part::FrontPawLeft});
        CHECK(moved(withRight(&KittenSidePose::upperArm, angle)) == armR);
        CHECK(moved(withRight(&KittenSidePose::frontPaw, angle)) == Parts{Part::FrontPawRight});
        CHECK(moved(withLeft(&KittenSidePose::thigh, angle)) ==
              Parts{Part::ThighLeft, Part::ShankLeft, Part::HindPawLeft});
        CHECK(moved(withLeft(&KittenSidePose::shank, angle)) ==
              Parts{Part::ShankLeft, Part::HindPawLeft});
        CHECK(moved(withRight(&KittenSidePose::thigh, angle)) ==
              Parts{Part::ThighRight, Part::ShankRight, Part::HindPawRight});
        CHECK(moved(withRight(&KittenSidePose::hindPaw, angle)) == Parts{Part::HindPawRight});
    }
    SECTION("the spine and the head") {
        Parts front{Part::Chest, Part::Head};
        front.insert(armL.begin(), armL.end());
        front.insert(armR.begin(), armR.end());
        CHECK(moved(with(&KittenPose::head, angle)) == Parts{Part::Head});
        CHECK(moved(with(&KittenPose::headYaw, angle)) == Parts{Part::Head});
        CHECK(moved(with(&KittenPose::chest, angle)) == front);
        CHECK(moved(with(&KittenPose::hips, angle)).size() == KittenRig::kPartCount);
        CHECK(moved(with(&KittenPose::yaw, angle)).size() == KittenRig::kPartCount);
        CHECK(moved(with(&KittenPose::lift, 0.03F)).size() == KittenRig::kPartCount);
    }
    SECTION("the tail") {
        CHECK(moved(with(&KittenPose::tailSweep, angle)) == tail);
        CHECK(moved(with(&KittenPose::tailBase, angle)) == tail);
        CHECK(moved(with(&KittenPose::tailMid, angle)) == Parts{Part::TailMid, Part::TailTip});
        CHECK(moved(with(&KittenPose::tailTip, angle)) == Parts{Part::TailTip});
    }
}

// ------------------------------------------------------------------ the lane lag
TEST_CASE("KittenRig::update chases the player's x with a kLaneLag time constant",
          "[game][kitten]") {
    KittenRig rig = makeRig();
    REQUIRE_THAT(rig.x(), within(KittenRig::kOffsetX));
    const float playerX = 2.0F;
    const float target = playerX + KittenRig::kOffsetX;
    const float gap = target - rig.x();

    SECTION("one time constant closes 1 - 1/e of the gap, whatever the frame rate") {
        const int steps = GENERATE(1, 8, 100);
        for (int i = 0; i < steps; ++i) {
            rig.update(KittenRig::kLaneLag / static_cast<float>(steps), {.playerX = playerX});
        }
        CHECK_THAT(rig.x(), within(target - (gap * std::exp(-1.0F)), 1e-4));
    }
    SECTION("it arrives: after one second it is within a millimetre of the target") {
        for (int i = 0; i < 60; ++i) {
            rig.update(kDt, {.playerX = playerX});
        }
        CHECK_THAT(rig.x(), within(target, 1e-3));
    }
    SECTION("it lags: after one 60 Hz frame it has moved only a fraction of the way") {
        rig.update(kDt, {.playerX = playerX});
        CHECK(rig.x() > KittenRig::kOffsetX);
        CHECK(rig.x() < target - (0.5F * gap));
    }
    SECTION("a zero delta time leaves x alone") {
        rig.update(0.0F, {.playerX = playerX});
        CHECK_THAT(rig.x(), within(KittenRig::kOffsetX));
    }
    SECTION("reset snaps instead of easing") {
        rig.reset(playerX);
        CHECK_THAT(rig.x(), within(target));
    }
}

TEST_CASE("The gallop's phase runs by distance and the wag's by time", "[game][kitten]") {
    KittenRig rig = makeRig();

    SECTION("one stride is one cycle, whatever the time; the clock runs at kTailRate") {
        rig.update(0.1F, {.distance = KittenRig::kStrideLength / 4.0F});
        CHECK_THAT(rig.phase(), within(kTau / 4.0F));
        CHECK_THAT(rig.tailPhase(), within(0.1F * KittenRig::kTailRate));
        rig.update(0.0F, {.distance = KittenRig::kStrideLength / 4.0F});
        CHECK_THAT(rig.phase(), within(kTau / 2.0F));
        CHECK_THAT(rig.tailPhase(), within(0.1F * KittenRig::kTailRate));
    }
    SECTION("standing still the phase waits and the clock runs on") {
        for (int i = 0; i < 30; ++i) {
            rig.update(kDt, {});
        }
        CHECK(rig.phase() == 0.0F);
        CHECK(rig.tailPhase() > 0.0F);
    }
    SECTION("both stay in [0, 2π) for large steps") {
        for (const float step : {10.0F, 0.123F, 100.0F, 1.4F}) {
            rig.update(step, {.distance = step});
            INFO(step);
            CHECK(rig.phase() >= 0.0F);
            CHECK(rig.phase() < kTau);
            CHECK(rig.tailPhase() >= 0.0F);
            CHECK(rig.tailPhase() < kTau);
        }
    }
    SECTION("the kitten takes the same ground as the runner: its stride is its own") {
        // About five and a half cycles a second at 8 m/s: a scurry beside the runner's five
        // steps.
        const float cyclesPerSecond = 8.0F / KittenRig::kStrideLength;
        CHECK(cyclesPerSecond > 4.0F);
        CHECK(cyclesPerSecond < 8.0F);
    }
}

// ------------------------------------------------------------------ standing
TEST_CASE("A new kitten stands: paws on the floor, the tail in a question mark",
          "[game][kitten][assets]") {
    const RealKitten& real = realKitten();
    KittenRig rig = real.rig;
    rig.reset(0.0F);
    const KittenPose joints = rig.joints();
    const float floorY = 1.25F;
    const Matrices m = rig.pose(floorY, -4.0F);

    SECTION("it is the stand: no gallop, no sit, no turn") {
        CHECK(rig.runWeight() == 0.0F);
        CHECK(rig.sitWeight() == 0.0F);
        CHECK(joints.yaw == 0.0F);
        CHECK(joints.headYaw == 0.0F);
        CHECK(joints.tailSweep == 0.0F);
        CHECK(m == rig.pose(floorY, -4.0F, joints));
    }
    SECTION("every sole is flat on the floor, and nothing is under it") {
        for (const Paw& paw : kPaws) {
            INFO(paw.name);
            CHECK_THAT(pointOf(m, paw.part, paw.sole).y, within(floorY, 1e-4));
            const math::Vec3 up =
                math::transformDirection(part(m, paw.part), math::Vec3(0.0F, 1.0F, 0.0F));
            checkVec(up, math::Vec3(0.0F, 1.0F, 0.0F), 1e-4);
        }
        CHECK_THAT(real.fur.lowest(m), within(floorY, 2e-3));
    }
    SECTION("the legs are a little bent, the same on both sides") {
        CHECK(joints.lift < 0.0F);
        CHECK(joints.lift > -0.04F);
        CHECK(joints.left.shank > deg(15.0F));
        CHECK(joints.left.forearm < deg(-10.0F));
        CHECK(fieldsOf(joints) == fieldsOf([&] {
                  KittenPose mirrored = joints;
                  std::swap(mirrored.left, mirrored.right);
                  return mirrored;
              }()));
    }
    SECTION("the tail is the sheet's question mark: back at the base, curling forward to the tip") {
        CHECK_THAT(joints.tailBase, within(deg(-30.0F)));
        CHECK_THAT(joints.tailMid, within(deg(40.0F)));
        CHECK_THAT(joints.tailTip, within(deg(55.0F)));
    }
    SECTION("the head looks a little up") {
        const math::Vec3 nose =
            math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
        CHECK(nose.y > 0.02F);
        CHECK(nose.y < 0.3F);
    }
}

// ------------------------------------------------------------------ the gallop
TEST_CASE("The gallop comes in while the kitten covers ground", "[game][kitten][assets]") {
    KittenRig rig = makeRig();
    const float step = 0.05F;

    SECTION("the weight rises at kPoseBlend per second and falls when it stands") {
        rig.update(0.5F / KittenRig::kPoseBlend, {.distance = step});
        CHECK_THAT(rig.runWeight(), within(0.5));
        rig.update(1.0F, {.distance = step});
        CHECK(rig.runWeight() == 1.0F);
        rig.update(0.25F / KittenRig::kPoseBlend, {});
        CHECK_THAT(rig.runWeight(), within(0.75));
        rig.update(1.0F, {});
        CHECK(rig.runWeight() == 0.0F);
    }
    SECTION("the blend goes through the S-curve: a quarter of the way in is under a sixth") {
        // On the hips' height, which the stand and the gallop both give as a plain number.
        const float standing = rig.joints().lift;
        KittenRig full = makeRig();
        full.update(1.0F, {.distance = step});
        rig.update(0.25F / KittenRig::kPoseBlend, {.distance = step});
        REQUIRE(rig.phase() == full.phase());
        REQUIRE_THAT(rig.runWeight(), within(0.25));
        const float galloping = full.joints().lift;
        REQUIRE(std::abs(galloping - standing) > 0.005F);
        CHECK_THAT(rig.joints().lift, within(standing + ((galloping - standing) * 0.15625F),
                                             1e-5)); // smoothstep(0.25)
    }
    SECTION("part of the way in, every paw is still above or on the floor") {
        const RealKitten& real = realKitten();
        for (const float cycles : {0.0F, 0.2F, 0.45F, 0.7F}) {
            for (const float weight : {0.2F, 0.5F, 0.8F}) {
                INFO("cycle " << cycles << ", weight " << weight);
                KittenRig blending = real.rig;
                blending.reset(0.0F);
                blending.update(weight / KittenRig::kPoseBlend,
                                {.distance = KittenRig::kStrideLength * (1.0F + cycles)});
                REQUIRE_THAT(blending.runWeight(), within(weight));
                CHECK(real.fur.lowest(blending.pose(0.0F, 0.0F)) > -0.01F);
            }
        }
    }
}

TEST_CASE("A planted paw stays where it landed", "[game][kitten]") {
    // The done-when of M4.16b, measured in the world: the kitten is moved down the track by the
    // distance the rig is fed, and the sole of each paw is watched through its contact. The
    // spine pitches all the while, carrying the shoulders back and forth over the front paws.
    const auto [speed, hz] = GENERATE(table<float, float>({
        {8.0F, 1000.0F},
        {16.0F, 2000.0F},
        {3.0F, 240.0F},
    }));
    INFO("speed " << speed << " m/s at " << hz << " Hz");
    KittenRig rig = gallopingRig();
    const float dt = 1.0F / hz;
    const float floorY = 0.5F;

    struct Contact {
        bool open{false};
        float zMin{0.0F};
        float zMax{0.0F};
        int samples{0};
    };
    std::array<Contact, 4> contacts{};
    std::array<int, 4> measured{};
    double distance = 0.0;
    const double total = 6.0 * static_cast<double>(KittenRig::kStrideLength);
    // A margin of one sample at each edge: the step that crosses an edge is on neither side.
    const float margin = (speed * dt) / KittenRig::kStrideLength;
    REQUIRE(kContact > 6.0F * margin); // a contact is at least five samples long
    while (distance < total) {
        rig.update(dt, {.distance = speed * dt});
        distance += static_cast<double>(speed * dt);
        const Matrices m = rig.pose(floorY, static_cast<float>(-distance)); // toward -z
        const float u = rig.phase() / kTau;
        for (std::size_t i = 0; i < kPaws.size(); ++i) {
            const Paw& paw = kPaws.at(i);
            Contact& contact = contacts.at(i);
            float place = u - paw.lands;
            place -= std::floor(place);
            const bool planted = place > margin && place < kContact - margin;
            if (!planted) {
                if (contact.open && contact.samples >= 3) {
                    INFO(paw.name << ", contact with " << contact.samples << " samples");
                    // The plan allows 2 cm. The path makes it nothing but float noise.
                    CHECK(contact.zMax - contact.zMin < 0.003F);
                    ++measured.at(i);
                }
                contact = Contact{};
                continue;
            }
            const math::Vec3 at = pointOf(m, paw.part, paw.sole);
            INFO(paw.name);
            CHECK_THAT(at.y, within(floorY, 2e-3)); // on the floor, not in it or over it
            if (!contact.open) {
                contact = Contact{.open = true, .zMin = at.z, .zMax = at.z, .samples = 0};
            }
            contact.zMin = std::min(contact.zMin, at.z);
            contact.zMax = std::max(contact.zMax, at.z);
            ++contact.samples;
        }
    }
    for (std::size_t i = 0; i < kPaws.size(); ++i) {
        INFO(kPaws.at(i).name);
        CHECK(measured.at(i) >= 4); // six cycles, one contact a cycle
    }
}

TEST_CASE("The gallop is a half-bound: two pairs of paws, two flights", "[game][kitten][assets]") {
    constexpr int kSamples = 400;
    const auto cycleOf = [](int i) { return static_cast<float>(i) / static_cast<float>(kSamples); };

    SECTION(
        "the footfalls: the front paws a tenth apart, the hind pair together, half a cycle on") {
        STATIC_CHECK(KittenRig::kLandFrontLeft == 0.0F);
        STATIC_CHECK(KittenRig::kLandFrontRight - KittenRig::kLandFrontLeft > 0.05F);
        STATIC_CHECK(KittenRig::kLandFrontRight - KittenRig::kLandFrontLeft < 0.15F);
        STATIC_CHECK(KittenRig::kLandHindRight >= 0.45F);
        STATIC_CHECK(KittenRig::kLandHindLeft - KittenRig::kLandHindRight > 0.0F);
        STATIC_CHECK(KittenRig::kLandHindLeft - KittenRig::kLandHindRight < 0.05F);
        // Every paw is planted for the same short share of the cycle.
        STATIC_CHECK(kContact > 0.05F);
        STATIC_CHECK(kContact < 0.2F);
    }
    SECTION("the gathered flight: all four paws off the floor and under the belly") {
        // Between the front pair leaving and the hind pair landing.
        const float cycles =
            (KittenRig::kLandFrontRight + kContact + KittenRig::kLandHindRight) / 2.0F;
        const KittenRig rig = gallopingAt(cycles);
        const Matrices m = rig.pose(0.0F, 0.0F);
        for (const Paw& paw : kPaws) {
            INFO(paw.name);
            CHECK(pointOf(m, paw.part, paw.sole).y > 0.01F);
        }
        // Forward is -z. The front paws are behind their shoulders, the hind paws ahead of the
        // hips: the four of them close together.
        CHECK(pivot(m, Part::FrontPawLeft).z > pivot(m, Part::UpperArmLeft).z);
        CHECK(pivot(m, Part::HindPawRight).z < pivot(m, Part::ThighRight).z);
        const float between = pivot(m, Part::HindPawRight).z - pivot(m, Part::FrontPawLeft).z;
        CHECK(between < 0.12F);
        CHECK(rig.joints().chest > deg(12.0F)); // and the back arched over them
    }
    SECTION(
        "the stretched flight: all four off the floor, front legs reaching, hind legs trailing") {
        const float cycles = (KittenRig::kLandHindLeft + kContact + 1.0F) / 2.0F;
        const KittenRig rig = gallopingAt(cycles);
        const Matrices m = rig.pose(0.0F, 0.0F);
        for (const Paw& paw : kPaws) {
            INFO(paw.name);
            CHECK(pointOf(m, paw.part, paw.sole).y > 0.01F);
        }
        CHECK(pivot(m, Part::FrontPawLeft).z < pivot(m, Part::UpperArmLeft).z - 0.05F);
        CHECK(pivot(m, Part::HindPawRight).z > pivot(m, Part::ThighRight).z + 0.05F);
        const float between = pivot(m, Part::HindPawRight).z - pivot(m, Part::FrontPawLeft).z;
        CHECK(between > 0.3F);            // a long kitten
        CHECK(rig.joints().chest < 0.0F); // and the back stretched flat
    }
    SECTION("the spine: the chest arches by kChestArch each way, the hips rock with it") {
        float most = -10.0F;
        float least = 10.0F;
        float mostHips = -10.0F;
        float leastHips = 10.0F;
        float whenMost = 0.0F;
        for (int i = 0; i < kSamples; ++i) {
            const KittenPose joints = gallopingAt(cycleOf(i)).joints();
            if (joints.chest > most) {
                most = joints.chest;
                whenMost = cycleOf(i);
            }
            least = std::min(least, joints.chest);
            mostHips = std::max(mostHips, joints.hips);
            leastHips = std::min(leastHips, joints.hips);
        }
        CHECK_THAT(most - least, within(2.0F * KittenRig::kChestArch, 1e-3));
        CHECK_THAT(mostHips - leastHips, within(2.0F * KittenRig::kHipsRock, 1e-3));
        CHECK_THAT(whenMost, within(KittenRig::kGather, 0.01));
        CHECK(most > deg(15.0F)); // about +20 in the gather
        CHECK(least < 0.0F);      // and under level in the stretch
    }
    SECTION("the gaze stays level while the spine pitches under it") {
        for (int i = 0; i < kSamples; ++i) {
            const Matrices m = gallopingAt(cycleOf(i)).pose(0.0F, 0.0F);
            const math::Vec3 nose =
                math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(nose.y, within(0.035, 0.01)); // two degrees up, all the way round
            CHECK(nose.z < -0.99F);
        }
    }
    SECTION("the hips ride low and bob twice a cycle, highest in the flights") {
        STATIC_CHECK(KittenRig::kRideHeight < 0.0F);
        for (int i = 0; i < kSamples; ++i) {
            const float lift = gallopingAt(cycleOf(i)).joints().lift;
            CHECK(lift >= KittenRig::kRideHeight - KittenRig::kBob - 1e-5F);
            CHECK(lift <= KittenRig::kRideHeight + KittenRig::kBob + 1e-5F);
        }
        const float gathered = gallopingAt(0.35F).joints().lift;
        const float stretched = gallopingAt(0.85F).joints().lift;
        const float frontDown = gallopingAt(0.1F).joints().lift;
        const float hindDown = gallopingAt(0.6F).joints().lift;
        CHECK(gathered > frontDown);
        CHECK(gathered > hindDown);
        CHECK(stretched > frontDown);
        CHECK(stretched > hindDown);
    }
    SECTION("no part of the kitten goes through the floor anywhere in the cycle") {
        const RealKitten& real = realKitten();
        KittenRig rig = real.rig;
        rig.reset(0.0F);
        rig.update(1.0F, {.distance = 1.0e-6F});
        rig.update(1.0F, {.distance = 1.0e-6F});
        for (int i = 0; i < 200; ++i) {
            INFO("at " << static_cast<float>(i) / 200.0F << " of the cycle");
            CHECK(real.fur.lowest(rig.pose(0.0F, 0.0F)) > -0.01F);
            rig.update(0.0F, {.distance = KittenRig::kStrideLength / 200.0F});
        }
    }
    SECTION("a planted sole is level; the knee and the elbow only ever bend their own way") {
        for (int i = 0; i < kSamples; ++i) {
            const KittenRig rig = gallopingAt(cycleOf(i));
            const KittenPose joints = rig.joints();
            for (const KittenSidePose* side : {&joints.left, &joints.right}) {
                CHECK(side->shank >= 0.0F);
                CHECK(side->forearm <= 0.0F);
            }
        }
        const Matrices m = gallopingAt(kContact / 2.0F).pose(0.0F, 0.0F);
        checkVec(
            math::transformDirection(part(m, Part::FrontPawLeft), math::Vec3(0.0F, 1.0F, 0.0F)),
            math::Vec3(0.0F, 1.0F, 0.0F), 1e-4);
        const Matrices hind =
            gallopingAt(KittenRig::kLandHindRight + (kContact / 2.0F)).pose(0.0F, 0.0F);
        checkVec(
            math::transformDirection(part(hind, Part::HindPawRight), math::Vec3(0.0F, 1.0F, 0.0F)),
            math::Vec3(0.0F, 1.0F, 0.0F), 1e-4);
    }
    SECTION("the cycle is continuous: no joint jumps, at the edges of a contact or at the wrap") {
        constexpr int kFine = 2000;
        const auto at = [](int i) {
            KittenPose joints =
                gallopingAt(static_cast<float>(i) / static_cast<float>(kFine)).joints();
            // The tail's springs do not move without time; the rest is the pose alone.
            return fieldsOf(joints);
        };
        std::array<float, kPoseFields> last = at(kFine - 1);
        for (int i = 0; i < kFine; ++i) {
            const std::array<float, kPoseFields> now = at(i);
            for (std::size_t f = 0; f < kPoseFields; ++f) {
                INFO("field " << f << " at step " << i);
                CHECK(std::isfinite(now.at(f)));
                // The sharpest moment is a leg leaving full stretch, where the bend grows like
                // a square root.
                CHECK(std::abs(now.at(f) - last.at(f)) < 0.2F);
            }
            last = now;
        }
    }
}

// ------------------------------------------------------------------ the sit
TEST_CASE("The kitten sits down behind a screen and stands up to run", "[game][kitten][assets]") {
    const RealKitten& real = realKitten();
    KittenRig rig = real.rig;
    rig.reset(0.0F);
    const float dt = 1.0F / 120.0F;
    const KittenMotion screen{.sit = true};

    SECTION("the weight takes kSitTime to come in, and the same to go") {
        rig.update(0.5F * KittenRig::kSitTime, screen);
        CHECK_THAT(rig.sitWeight(), within(0.5));
        rig.update(1.0F, screen);
        CHECK(rig.sitWeight() == 1.0F);
        rig.update(0.25F * KittenRig::kSitTime, {});
        CHECK_THAT(rig.sitWeight(), within(0.75));
        rig.update(1.0F, {});
        CHECK(rig.sitWeight() == 0.0F);
    }
    SECTION("it does not sit while it is still moving, whatever the screen") {
        rig.update(0.2F, {.distance = 0.5F, .sit = true});
        CHECK(rig.sitWeight() == 0.0F);
        CHECK(rig.runWeight() == 1.0F);
        // Once it has stopped, it sits, and the gallop goes as the sit comes.
        rig.update(0.1F, screen);
        CHECK(rig.sitWeight() > 0.0F);
        CHECK(rig.runWeight() < 1.0F);
    }
    SECTION("seated: the hip joints 9 cm up, the paws on the floor, the rump on it too") {
        // The done-when of M4.16d.
        rig.update(1.0F, screen);
        rig.update(1.0F, screen);
        const float floorY = 0.75F;
        const Matrices m = rig.pose(floorY, -3.0F);
        CHECK_THAT(pivot(m, Part::Hips).y - floorY, within(0.09, 0.01));
        for (const Paw& paw : kPaws) {
            INFO(paw.name);
            CHECK_THAT(pointOf(m, paw.part, paw.sole).y, within(floorY, 2e-3));
            CHECK_THAT(real.fur.lowestOf(m, paw.part), within(floorY, 0.01));
        }
        CHECK_THAT(real.fur.lowestOf(m, Part::Hips), within(floorY, 0.015)); // the rump
        CHECK(real.fur.lowest(m) > floorY - 0.015F);
        // Upright: the chest is over the hips, not ahead of them as it is standing.
        const Matrices standing = real.rig.pose(floorY, -3.0F, KittenPose{});
        CHECK(pivot(m, Part::Head).z > pivot(standing, Part::Head).z + 0.05F);
        CHECK(pivot(m, Part::Chest).y > pivot(m, Part::Hips).y + 0.05F);
        // The tail is laid behind, not held up.
        CHECK(pivot(m, Part::TailTip).y < pivot(m, Part::Hips).y + 0.06F);
        CHECK(pivot(m, Part::TailTip).z > pivot(m, Part::Hips).z + 0.15F);
        // And it still looks ahead.
        const math::Vec3 nose =
            math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
        CHECK(std::abs(nose.y) < 0.2F);
    }
    SECTION("all the way down and up again, the paws stay on the floor and nothing sinks") {
        for (int i = 0; i < 80; ++i) {
            rig.update(dt, i < 40 ? screen : KittenMotion{});
            const Matrices m = rig.pose(0.0F, 0.0F);
            INFO("step " << i << ", sit weight " << rig.sitWeight());
            for (const Paw& paw : kPaws) {
                // Half way down a straight front leg is 3 mm short of the floor: its
                // shoulder is on the way back and has not yet come down.
                CHECK_THAT(pointOf(m, paw.part, paw.sole).y, within(0.0, 5e-3));
            }
            CHECK(real.fur.lowest(m) > -0.015F);
        }
        CHECK(rig.sitWeight() < 0.05F);
    }
    SECTION("it eases: the first step down is a small one") {
        const float standing = rig.joints().lift;
        rig.update(dt, screen);
        const float first = standing - rig.joints().lift;
        rig.update(0.5F * KittenRig::kSitTime, screen);
        const float before = rig.joints().lift;
        rig.update(dt, screen);
        const float middle = before - rig.joints().lift;
        CHECK(first > 0.0F);
        CHECK(first < 0.2F * middle);
    }
}

// ------------------------------------------------------------------ the turn
TEST_CASE("A lane change turns the kitten into it, head first", "[game][kitten]") {
    KittenRig rig = gallopingRig();
    const float dt = 1.0F / 120.0F;
    const auto towardLane = [](float playerX) {
        return KittenMotion{.distance = 8.0F / 120.0F, .playerX = playerX};
    };

    SECTION("moving toward +x the body and the head turn toward +x, and are capped") {
        float mostYaw = 0.0F;
        float mostHead = 0.0F;
        for (int i = 0; i < 60; ++i) {
            rig.update(dt, towardLane(2.0F));
            const KittenPose joints = rig.joints();
            CHECK(joints.yaw >= 0.0F);
            CHECK(joints.yaw <= KittenRig::kMaxYaw + 1e-5F);
            CHECK(joints.yaw + joints.headYaw <= KittenRig::kMaxHeadYaw + 1e-5F);
            mostYaw = std::max(mostYaw, joints.yaw);
            mostHead = std::max(mostHead, joints.yaw + joints.headYaw);
        }
        CHECK(mostYaw > 0.4F * KittenRig::kMaxYaw);
        CHECK(mostHead > 0.5F * KittenRig::kMaxHeadYaw);
    }
    SECTION("the other way is the mirror") {
        KittenRig other = rig;
        for (int i = 0; i < 12; ++i) {
            rig.update(dt, towardLane(2.0F));
            other.update(dt, towardLane(-2.0F));
        }
        CHECK(rig.joints().yaw > 0.0F);
        CHECK_THAT(other.joints().yaw, within(-rig.joints().yaw, 1e-5));
        CHECK_THAT(other.joints().headYaw, within(-rig.joints().headYaw, 1e-5));
    }
    SECTION("the head leads: it has turned further than the body in the first steps") {
        STATIC_CHECK(KittenRig::kHeadYawRate > KittenRig::kYawRate);
        for (int i = 0; i < 4; ++i) {
            rig.update(dt, towardLane(2.0F));
            const KittenPose joints = rig.joints();
            INFO("step " << i);
            CHECK(joints.headYaw > 0.0F);                    // ahead of the body
            CHECK(joints.yaw + joints.headYaw > joints.yaw); // in the world too
        }
        // In the picture: the nose points further right than the spine.
        const Matrices m = rig.pose(0.0F, 0.0F);
        const math::Vec3 nose =
            math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
        const math::Vec3 spine =
            math::transformDirection(part(m, Part::Hips), math::Vec3(0.0F, 0.0F, 1.0F));
        CHECK(nose.x > spine.x);
        CHECK(spine.x > 0.0F);
    }
    SECTION("it eases in: no snap on the step the lane change starts") {
        rig.update(dt, towardLane(2.0F));
        CHECK(rig.joints().yaw > 0.0F);
        CHECK(rig.joints().yaw < 0.1F * KittenRig::kMaxYaw);
    }
    SECTION("arrived, it runs straight again: the turn settles and does not swing past") {
        for (int i = 0; i < 180; ++i) {
            rig.update(dt, towardLane(2.0F));
            CHECK(rig.joints().yaw > -1e-5F);
            CHECK(rig.joints().yaw + rig.joints().headYaw > -1e-5F);
        }
        CHECK_THAT(rig.joints().yaw, within(0.0, 2e-3));
        CHECK_THAT(rig.joints().headYaw, within(0.0, 2e-3));
        CHECK_THAT(rig.x(), within(2.0F + KittenRig::kOffsetX, 1e-3));
    }
    SECTION("the tail trails the turn: it sweeps away from the side the kitten moves to") {
        float most = 0.0F;
        for (int i = 0; i < 30; ++i) {
            rig.update(dt, towardLane(2.0F));
            most = std::min(most, rig.joints().tailSweep);
            CHECK(rig.joints().tailSweep >= -KittenRig::kMaxSweep - 1e-5F);
        }
        CHECK(most < -0.3F * KittenRig::kMaxSweep);
        for (int i = 0; i < 180; ++i) {
            rig.update(dt, towardLane(2.0F));
        }
        CHECK_THAT(rig.joints().tailSweep, within(0.0, 5e-3)); // and comes back
    }
    SECTION("the same turn at 30, 60, 120 and 144 frames a second") {
        const auto turned = [](float hz, float seconds) {
            KittenRig r = gallopingRig();
            const float step = 1.0F / hz;
            const int steps = static_cast<int>(std::lround(seconds * hz));
            for (int i = 0; i < steps; ++i) {
                r.update(step, {.distance = 8.0F * step, .playerX = 2.0F});
            }
            const KittenPose joints = r.joints();
            return std::array<float, 4>{r.x(), joints.yaw, joints.yaw + joints.headYaw,
                                        joints.tailSweep};
        };
        for (const float seconds : {1.0F / 6.0F, 1.0F / 3.0F, 0.5F}) {
            const std::array<float, 4> at30 = turned(30.0F, seconds);
            for (const float hz : {60.0F, 120.0F, 144.0F}) {
                INFO(hz << " Hz, " << seconds << " s");
                const std::array<float, 4> other = turned(hz, seconds);
                CHECK_THAT(other.at(0), within(at30.at(0), 1e-4)); // x: the ease is exact
                // The springs chase targets that move within a step, so the coarse rate is a
                // little behind: within three degrees of the fine ones.
                CHECK_THAT(other.at(1), within(at30.at(1), 0.05));
                CHECK_THAT(other.at(2), within(at30.at(2), 0.05));
                CHECK_THAT(other.at(3), within(at30.at(3), 0.05));
            }
        }
    }
}

// ------------------------------------------------------------------ the tail
TEST_CASE("The tail follows on springs: the base first, the tip last", "[game][kitten]") {
    STATIC_CHECK(KittenRig::kTailBaseRate > KittenRig::kTailMidRate);
    STATIC_CHECK(KittenRig::kTailMidRate > KittenRig::kTailTipRate);
    KittenRig rig = makeRig();
    const float dt = 1.0F / 120.0F;
    const KittenMotion run{.distance = 8.0F / 120.0F};
    const KittenPose standing = rig.joints();

    SECTION("starting to run, the curl streams back, and each link is later than the one before") {
        // How far each link has gone of its own way from the stand's curl to the gallop's.
        KittenRig settled = gallopingRig();
        for (int i = 0; i < 240; ++i) {
            settled.update(dt, run);
        }
        const KittenPose streamed = settled.joints();
        for (int i = 0; i < 6; ++i) {
            rig.update(dt, run);
        }
        const KittenPose early = rig.joints();
        const auto share = [](float from, float now, float to) {
            return (now - from) / (to - from);
        };
        const float base = share(standing.tailBase, early.tailBase, streamed.tailBase);
        const float mid = share(standing.tailMid, early.tailMid, streamed.tailMid);
        const float tip = share(standing.tailTip, early.tailTip, streamed.tailTip);
        CHECK(base > 0.0F);
        CHECK(base < 0.6F); // not snapped there
        CHECK(base > mid);
        CHECK(mid > tip);
        CHECK(tip > 0.0F);
        // Streamed: the base laid back, the curl opened out.
        CHECK(streamed.tailBase < deg(-45.0F));
        CHECK(streamed.tailTip < deg(35.0F));
    }
    SECTION("no link ever snaps: a 120 Hz step moves it a few degrees at most") {
        KittenPose last = rig.joints();
        for (int i = 0; i < 360; ++i) {
            // Run, stop behind a screen, run again.
            rig.update(dt, (i / 120) % 2 == 0 ? run : KittenMotion{.sit = true});
            const KittenPose now = rig.joints();
            CHECK(std::abs(now.tailBase - last.tailBase) < deg(4.0F));
            CHECK(std::abs(now.tailMid - last.tailMid) < deg(4.0F));
            CHECK(std::abs(now.tailTip - last.tailTip) < deg(4.0F));
            CHECK(std::abs(now.tailSweep - last.tailSweep) < deg(4.0F));
            last = now;
        }
    }
    SECTION("in the gallop the tail gives back the hips' rock, softened: it trails the spine") {
        // The base's target swings with the hips, kTailHold of their rock each way. The spring
        // is slower than the stride, so the tail moves less than that, and less at the tip.
        KittenRig galloping = gallopingRig();
        float baseLow = 10.0F;
        float baseHigh = -10.0F;
        float tipLow = 10.0F;
        float tipHigh = -10.0F;
        for (int i = 0; i < 480; ++i) {
            galloping.update(dt, run);
            if (i < 240) {
                continue; // let the start die away
            }
            const KittenPose joints = galloping.joints();
            baseLow = std::min(baseLow, joints.tailBase);
            baseHigh = std::max(baseHigh, joints.tailBase);
            tipLow = std::min(tipLow, joints.tailTip);
            tipHigh = std::max(tipHigh, joints.tailTip);
        }
        const float baseSwing = baseHigh - baseLow;
        const float tipSwing = tipHigh - tipLow;
        CHECK(baseSwing > deg(1.0F)); // it does move with the stride
        CHECK(baseSwing < 2.0F * KittenRig::kTailHold * KittenRig::kHipsRock);
        CHECK(tipSwing < baseSwing);
    }
    SECTION("standing, the tail wags on the clock; galloping, it does not") {
        float low = 0.0F;
        float high = 0.0F;
        for (int i = 0; i < 240; ++i) {
            rig.update(dt, {});
            low = std::min(low, rig.joints().tailSweep);
            high = std::max(high, rig.joints().tailSweep);
        }
        CHECK(high > 0.3F * KittenRig::kTailSwing);
        CHECK(low < -0.3F * KittenRig::kTailSwing);
        CHECK(high <= KittenRig::kTailSwing);
        CHECK(low >= -KittenRig::kTailSwing);
        KittenRig galloping = gallopingRig();
        for (int i = 0; i < 240; ++i) {
            galloping.update(dt, run);
            if (i > 60) {
                CHECK_THAT(galloping.joints().tailSweep, within(0.0, 2e-3));
            }
        }
    }
    SECTION("the same tail at 30, 60, 120 and 144 frames a second, sitting down") {
        // Standing to sitting: the links' targets move with the sit's weight, which every rate
        // steps to the same value at the same time.
        const auto seated = [](float hz, float seconds) {
            KittenRig r = makeRig();
            const float step = 1.0F / hz;
            const int steps = static_cast<int>(std::lround(seconds * hz));
            for (int i = 0; i < steps; ++i) {
                r.update(step, {.sit = true});
            }
            const KittenPose joints = r.joints();
            return std::array<float, 3>{joints.tailBase, joints.tailMid, joints.tailTip};
        };
        for (const float seconds : {1.0F / 6.0F, 1.0F / 3.0F, 1.0F}) {
            const std::array<float, 3> at30 = seated(30.0F, seconds);
            for (const float hz : {60.0F, 120.0F, 144.0F}) {
                INFO(hz << " Hz, " << seconds << " s");
                const std::array<float, 3> other = seated(hz, seconds);
                for (std::size_t i = 0; i < 3; ++i) {
                    CHECK_THAT(other.at(i), within(at30.at(i), 0.04));
                }
            }
        }
    }
}

// ------------------------------------------------------------------ reset
// ------------------------------------------------------------------ M4.17e: facing the menu
TEST_CASE("The kitten turns on the spot: `facing` round to the menu's camera and back",
          "[game][kitten]") {
    KittenRig rig = makeRig();

    SECTION("facing is the game's word, taken at once and eased, and clamped") {
        CHECK(rig.joints().turn == 0.0F);
        rig.update(0.0F, {.facing = 1.0F});
        CHECK_THAT(rig.joints().turn, within(math::kPi, 1e-6));
        rig.update(0.0F, {.facing = 0.5F});
        CHECK_THAT(rig.joints().turn, within(0.5F * math::kPi, 1e-6));
        rig.update(0.0F, {.facing = 9.0F});
        CHECK_THAT(rig.joints().turn, within(math::kPi, 1e-6));
        rig.update(0.0F, {.facing = -1.0F});
        CHECK(rig.joints().turn == 0.0F);
    }
    SECTION("turned round, every part is mirrored through the point it stands on") {
        KittenPose joints = rig.joints();
        joints.yaw = deg(10.0F); // a turn into a lane on top: the two add up
        joints.hips = deg(8.0F);
        const float floorY = 0.5F;
        const float z = -20.0F;
        const auto ahead = rig.pose(floorY, z, joints);
        joints.turn = math::kPi;
        const auto turned = rig.pose(floorY, z, joints);
        const math::Vec3 spot(rig.x(), floorY, z);
        for (std::size_t i = 0; i < KittenRig::kPartCount; ++i) {
            CAPTURE(i);
            const math::Vec3 local(0.02F, 0.03F, 0.04F);
            const math::Vec3 a = math::transformPoint(ahead.at(i), local) - spot;
            const math::Vec3 b = math::transformPoint(turned.at(i), local) - spot;
            CHECK_THAT(b.x, within(-a.x, 1e-4));
            CHECK_THAT(b.y, within(a.y, 1e-4));
            CHECK_THAT(b.z, within(-a.z, 1e-4));
        }
    }
    SECTION("it sits facing the camera: the sit is the same pose, only turned") {
        for (int step = 0; step < 240; ++step) {
            rig.update(1.0F / 120.0F, {.sit = true, .facing = 1.0F});
        }
        CHECK(rig.sitWeight() == 1.0F);
        CHECK_THAT(rig.joints().turn, within(math::kPi, 1e-6));
        KittenRig other = makeRig();
        for (int step = 0; step < 240; ++step) {
            other.update(1.0F / 120.0F, {.sit = true});
        }
        // The same joints but for the turn. Not to the bit: on the menu it also moved in to
        // her feet, and the springs of that move are still dying away.
        KittenPose turned = rig.joints();
        turned.turn = 0.0F;
        const std::array<float, kPoseFields> a = fieldsOf(turned);
        const std::array<float, kPoseFields> b = fieldsOf(other.joints());
        bool same = true;
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            same = same && std::fabs(a.at(i) - b.at(i)) < 1e-3F;
        }
        CHECK(same);
    }
    SECTION("on the menu it sits in close, at her feet, and goes back out for the run") {
        STATIC_CHECK(KittenRig::kMenuOffsetX > KittenRig::kOffsetX); // both to her left: nearer
        STATIC_CHECK(KittenRig::kMenuOffsetX < -0.3F);               // but clear of her foot
        STATIC_CHECK(KittenRig::kMenuOffsetZ < KittenRig::kOffsetZ);
        CHECK_THAT(rig.x(), within(KittenRig::kOffsetX));
        CHECK(rig.offsetZ() == KittenRig::kOffsetZ);
        for (int step = 0; step < 240; ++step) {
            rig.update(1.0F / 120.0F, {.sit = true, .facing = 1.0F});
        }
        CHECK_THAT(rig.x(), within(KittenRig::kMenuOffsetX, 1e-3));
        CHECK_THAT(rig.offsetZ(), within(KittenRig::kMenuOffsetZ, 1e-6));
        // Half way out the place is between the two, and it follows the player's x as ever.
        rig.update(0.0F, {.playerX = 0.0F, .facing = 0.5F});
        CHECK_THAT(rig.offsetZ(),
                   within(0.5F * (KittenRig::kOffsetZ + KittenRig::kMenuOffsetZ), 1e-5));
        for (int step = 0; step < 240; ++step) {
            rig.update(1.0F / 120.0F, {.playerX = 2.0F});
        }
        CHECK_THAT(rig.x(), within(2.0F + KittenRig::kOffsetX, 1e-3));
        CHECK(rig.offsetZ() == KittenRig::kOffsetZ);
    }
    SECTION("lerp blends the turn, and reset faces down the track") {
        KittenPose a;
        KittenPose b;
        b.turn = math::kPi;
        CHECK_THAT(lerp(a, b, 0.5F).turn, within(0.5F * math::kPi, 1e-6));
        rig.update(0.0F, {.facing = 1.0F});
        rig.reset(0.0F);
        CHECK(rig.joints().turn == 0.0F);
    }
}

TEST_CASE("KittenRig::reset stands the kitten beside the player, at rest", "[game][kitten]") {
    KittenRig rig = gallopingAt(0.3F);
    for (int i = 0; i < 10; ++i) {
        rig.update(kDt, {.distance = 0.1F, .playerX = 2.0F});
    }
    rig.update(0.1F, {.playerX = 2.0F, .sit = true});
    REQUIRE(rig.phase() > 0.0F);
    REQUIRE(rig.tailPhase() > 0.0F);
    REQUIRE(rig.joints().yaw != 0.0F);

    rig.reset(-2.0F);
    CHECK_THAT(rig.x(), within(-2.0F + KittenRig::kOffsetX));
    CHECK(rig.phase() == 0.0F);
    CHECK(rig.tailPhase() == 0.0F);
    CHECK(rig.runWeight() == 0.0F);
    CHECK(rig.sitWeight() == 0.0F);
    KittenRig fresh = makeRig();
    fresh.reset(-2.0F);
    CHECK(fieldsOf(rig.joints()) == fieldsOf(fresh.joints()));
    CHECK(rig.pose(0.0F, 0.0F) == fresh.pose(0.0F, 0.0F));
    // And nothing is left moving: a step later the two still agree.
    rig.update(kDt, {.playerX = -2.0F});
    fresh.update(kDt, {.playerX = -2.0F});
    CHECK(fieldsOf(rig.joints()) == fieldsOf(fresh.joints()));
    // A rig just made is a rig just reset.
    CHECK(fieldsOf(makeRig().joints()) == fieldsOf([] {
              KittenRig r = makeRig();
              r.reset(0.0F);
              return r.joints();
          }()));
}

// ------------------------------------------------------------------ per frame cost
TEST_CASE("KittenRig::update, joints and pose never allocate", "[game][kitten]") {
    KittenRig rig = makeRig();

    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        rig.update(kDt, {.distance = i % 200 < 150 ? 0.15F : 0.0F,
                         .playerX = (static_cast<float>((i / 100) % 3) * 2.0F) - 2.0F,
                         .sit = i % 200 >= 150});
        const KittenPose joints = rig.joints();
        const Matrices m = rig.pose(0.0F, -static_cast<float>(i));
        const Matrices other = rig.pose(0.0F, 0.0F, lerp(joints, KittenPose{}, 0.5F));
        CHECK(m.at(0).at(3, 3) == 1.0F);
        CHECK(other.at(17).at(3, 3) == 1.0F);
    }
    CHECK(g_allocations == before);
}
