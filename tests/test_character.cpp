// M3.3, M4.15a, M4.15b: the character rig - sockets from kit.txt, a pose as joint angles, the
// tree that turns a pose into fifteen part matrices, two-bone leg IK, a distance-driven run
// cycle whose planted foot does not slip, and the stand, run and jump blends. Pure math, no GL.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/character.hpp"
#include "game/kit.hpp"
#include "game/player.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;
using Catch::Matchers::WithinAbs;
using game::CharacterPose;
using game::CharacterRig;
using game::CharacterSkeleton;
using game::Kit;
using game::LegAngles;
using game::PlayerState;
using game::SidePose;
using Part = game::CharacterRig::Part;
using Matrices = std::array<math::Mat4, CharacterRig::kPartCount>;

namespace {

constexpr double kEps = 1e-5;
constexpr float kTau = 2.0F * math::kPi;

// WithinAbs takes doubles; these spell the float -> double promotion out (-Wdouble-promotion).
Catch::Matchers::WithinAbsMatcher within(double want, double eps = kEps) {
    return WithinAbs(want, eps);
}
Catch::Matchers::WithinAbsMatcher within(float want, double eps = kEps) {
    return WithinAbs(static_cast<double>(want), eps);
}

// The runner's sockets as assets/kit.txt declares them (tools/kit_runner.py through kit.json).
constexpr CharacterSkeleton kSkeleton{
    .waist = math::Vec3(0.0F, 0.12F, 0.0F),
    .hipLeft = math::Vec3(-0.1F, 0.0F, 0.0F),
    .hipRight = math::Vec3(0.1F, 0.0F, 0.0F),
    .neck = math::Vec3(0.0F, 0.52F, 0.0F),
    .shoulderLeft = math::Vec3(-0.25F, 0.37F, 0.0F),
    .shoulderRight = math::Vec3(0.25F, 0.37F, 0.0F),
    .elbow = math::Vec3(0.0F, -0.27F, 0.0F),
    .wrist = math::Vec3(0.0F, -0.23F, 0.0F),
    .knee = math::Vec3(0.0F, -0.375F, 0.0F),
    .ankle = math::Vec3(0.0F, -0.34F, 0.0F),
};
constexpr float kSole = 0.085F;    // runner_foot: the sole is this far under the ankle
constexpr float kToe = 0.2F;       // runner_foot: the toe is this far in front of it (+z)
constexpr float kThigh = 0.375F;   // hip to knee
constexpr float kShin = 0.34F;     // knee to ankle
constexpr float kUpperArm = 0.27F; // shoulder to elbow
constexpr float kForearm = 0.23F;  // elbow to wrist
constexpr math::Vec3 kOrigin{math::Vec3(0.0F, 0.0F, 0.0F)};

const math::Mat4& part(const Matrices& m, Part p) {
    return m.at(static_cast<std::size_t>(p));
}

// Where a part's own origin (its pivot, the joint it turns about) lands in the world.
math::Vec3 pivot(const Matrices& m, Part p) {
    return math::transformPoint(part(m, p), kOrigin);
}

// Where a point of a part's own mesh lands in the world.
math::Vec3 pointOf(const Matrices& m, Part p, math::Vec3 local) {
    return math::transformPoint(part(m, p), local);
}

void checkVec(math::Vec3 got, math::Vec3 want, double eps = kEps) {
    CHECK_THAT(got.x, within(want.x, eps));
    CHECK_THAT(got.y, within(want.y, eps));
    CHECK_THAT(got.z, within(want.z, eps));
}

// Every field of a pose in declaration order: seventeen floats. A field added to either struct
// changes the size and stops the build here, before a test can forget it.
constexpr std::size_t kPoseFields = 17;
static_assert(sizeof(SidePose) == 6 * sizeof(float));
static_assert(sizeof(CharacterPose) == kPoseFields * sizeof(float));
std::array<float, kPoseFields> fieldsOf(const CharacterPose& p) {
    return {p.lift,          p.pelvis,         p.chest,           p.twist,       p.head,
            p.left.upperArm, p.left.armSpread, p.left.elbow,      p.left.thigh,  p.left.knee,
            p.left.foot,     p.right.upperArm, p.right.armSpread, p.right.elbow, p.right.thigh,
            p.right.knee,    p.right.foot};
}

constexpr float deg(float degrees) {
    return math::radians(degrees);
}

// The reference poses of tools/blender_render.py (RUNNER_POSES), degrees there, radians here.
constexpr CharacterPose kRunPose{
    .lift = 0.06F,
    .pelvis = deg(8.0F),
    .chest = deg(14.0F),
    .twist = deg(10.0F),
    .head = deg(-12.0F),
    .left = {.upperArm = deg(45.0F),
             .armSpread = deg(10.0F),
             .elbow = deg(-60.0F),
             .thigh = deg(-70.0F),
             .knee = deg(85.0F),
             .foot = deg(-10.0F)},
    .right = {.upperArm = deg(-50.0F),
              .armSpread = deg(10.0F),
              .elbow = deg(-85.0F),
              .thigh = deg(28.0F),
              .knee = deg(65.0F),
              .foot = deg(30.0F)},
};
constexpr CharacterPose kJumpPose{
    .lift = 0.2F,
    .pelvis = deg(-5.0F),
    .chest = deg(12.0F),
    .head = deg(-8.0F),
    .left = {.upperArm = deg(-40.0F),
             .armSpread = deg(35.0F),
             .elbow = deg(-70.0F),
             .thigh = deg(-80.0F),
             .knee = deg(110.0F),
             .foot = deg(25.0F)},
    .right = {.upperArm = deg(-30.0F),
              .armSpread = deg(35.0F),
              .elbow = deg(-70.0F),
              .thigh = deg(-55.0F),
              .knee = deg(120.0F),
              .foot = deg(30.0F)},
};
constexpr CharacterPose kSlidePose{
    .lift = -0.48F,
    .pelvis = deg(-50.0F),
    .chest = deg(28.0F),
    .head = deg(10.0F),
    .left = {.upperArm = deg(-30.0F),
             .armSpread = deg(30.0F),
             .elbow = deg(-30.0F),
             .thigh = deg(-40.0F),
             .knee = deg(8.0F),
             .foot = deg(-15.0F)},
    .right = {.upperArm = deg(50.0F),
              .armSpread = deg(30.0F),
              .elbow = deg(-20.0F),
              .thigh = deg(35.0F),
              .knee = deg(125.0F),
              .foot = deg(10.0F)},
};

// The nine part assets with their sockets. A filler first, so that no part sits at kit position
// 0 by luck: crate 0, pelvis 1, chest 2, head 3, upper arm 4, forearm 5, hand 6, thigh 7,
// shin 8, foot 9. The bounds are not read by the rig.
struct AssetLines {
    std::string_view name;
    std::string_view sockets; // its attach lines
};
constexpr std::array<AssetLines, 9> kRunnerAssets{{
    {.name = "runner_pelvis",
     .sockets = "attach runner_pelvis waist 0 0.12 0\n"
                "attach runner_pelvis hip_l -0.1 0 0\n"
                "attach runner_pelvis hip_r 0.1 0 0\n"},
    {.name = "runner_chest",
     .sockets = "attach runner_chest neck 0 0.52 0\n"
                "attach runner_chest shoulder_l -0.25 0.37 0\n"
                "attach runner_chest shoulder_r 0.25 0.37 0\n"},
    {.name = "runner_head", .sockets = ""},
    {.name = "runner_upper_arm", .sockets = "attach runner_upper_arm elbow 0 -0.27 0\n"},
    {.name = "runner_forearm", .sockets = "attach runner_forearm wrist 0 -0.23 0\n"},
    {.name = "runner_hand", .sockets = ""},
    {.name = "runner_thigh", .sockets = "attach runner_thigh knee 0 -0.375 0\n"},
    {.name = "runner_shin", .sockets = "attach runner_shin ankle 0 -0.34 0\n"},
    {.name = "runner_foot", .sockets = ""},
}};

std::string assetLine(std::string_view name) {
    return "asset " + std::string(name) + " models/" + std::string(name) +
           ".obj 12 0 0 0 1 1 1 none\n";
}

// The smallest kit a rig can be built from. `withoutSocket` drops the attach line that holds
// that text, `withoutAsset` a whole asset with its sockets.
std::string rigKitText(std::string_view withoutSocket = "", std::string_view withoutAsset = "") {
    std::string text = assetLine("crate");
    for (const AssetLines& asset : kRunnerAssets) {
        if (asset.name == withoutAsset) {
            continue;
        }
        text += assetLine(asset.name);
        std::string_view rest = asset.sockets;
        while (!rest.empty()) {
            const std::size_t end = rest.find('\n') + 1;
            const std::string_view line = rest.substr(0, end);
            if (withoutSocket.empty() || line.find(withoutSocket) == std::string_view::npos) {
                text += line;
            }
            rest.remove_prefix(end);
        }
    }
    return text;
}

// A rig over kSkeleton, built the only way there is: CharacterRig::create on a kit. No model file
// is opened, so the models need not exist.
CharacterRig makeRig() {
    const TempDir tmp;
    Kit kit;
    if (!kit.load(tmp.write("rig.txt", rigKitText()))) {
        std::abort();
    }
    const std::optional<CharacterRig> rig = CharacterRig::create(kit);
    if (!rig) {
        std::abort();
    }
    return *rig;
}

// A rig in the run: the run weight at 1, the phase all but 0 (the left foot landing).
CharacterRig runningRig() {
    CharacterRig rig = makeRig();
    rig.update(1.0F, 1.0e-6F, PlayerState::Grounded);
    return rig;
}

// A running rig `cycles` of a cycle on: no time passes, so only the phase moves.
CharacterRig runningAt(float cycles) {
    CharacterRig rig = runningRig();
    rig.update(0.0F, CharacterRig::kStrideLength * cycles, PlayerState::Grounded);
    return rig;
}

// The share of the cycle one foot is planted for: from its landing, at phase 0 for the left
// foot and pi for the right one.
constexpr float kContact = CharacterRig::kContactLength / CharacterRig::kStrideLength;

// Where the leg's own maths puts the ankle against the hip: forward and down, m, from the two
// angles solveLeg returns (the thigh from straight down, positive back; the knee's bend).
std::pair<float, float> ankleOf(LegAngles leg) {
    const float forward =
        (-kThigh * std::sin(leg.thigh)) - (kShin * std::sin(leg.thigh + leg.knee));
    const float down = (kThigh * std::cos(leg.thigh)) + (kShin * std::cos(leg.thigh + leg.knee));
    return {forward, down};
}

// Each part with the part it hangs from and the socket between them. The pelvis is the root.
struct Bone {
    Part child{Part::Pelvis};
    Part parent{Part::Pelvis};
    math::Vec3 socket;
};
constexpr std::array<Bone, 14> kBones{{
    {.child = Part::Chest, .parent = Part::Pelvis, .socket = kSkeleton.waist},
    {.child = Part::Head, .parent = Part::Chest, .socket = kSkeleton.neck},
    {.child = Part::UpperArmLeft, .parent = Part::Chest, .socket = kSkeleton.shoulderLeft},
    {.child = Part::ForearmLeft, .parent = Part::UpperArmLeft, .socket = kSkeleton.elbow},
    {.child = Part::HandLeft, .parent = Part::ForearmLeft, .socket = kSkeleton.wrist},
    {.child = Part::UpperArmRight, .parent = Part::Chest, .socket = kSkeleton.shoulderRight},
    {.child = Part::ForearmRight, .parent = Part::UpperArmRight, .socket = kSkeleton.elbow},
    {.child = Part::HandRight, .parent = Part::ForearmRight, .socket = kSkeleton.wrist},
    {.child = Part::ThighLeft, .parent = Part::Pelvis, .socket = kSkeleton.hipLeft},
    {.child = Part::ShinLeft, .parent = Part::ThighLeft, .socket = kSkeleton.knee},
    {.child = Part::FootLeft, .parent = Part::ShinLeft, .socket = kSkeleton.ankle},
    {.child = Part::ThighRight, .parent = Part::Pelvis, .socket = kSkeleton.hipRight},
    {.child = Part::ShinRight, .parent = Part::ThighRight, .socket = kSkeleton.knee},
    {.child = Part::FootRight, .parent = Part::ShinRight, .socket = kSkeleton.ankle},
}};

// A pose with one thing set and the rest at rest. Spelled as functions and not as partial
// designated initializers: `left` and `right` have no initializer of their own, and clang warns
// when a designated list leaves such a member out.
CharacterPose leftSide(const SidePose& side) {
    CharacterPose pose;
    pose.left = side;
    return pose;
}
CharacterPose rightSide(const SidePose& side) {
    CharacterPose pose;
    pose.right = side;
    return pose;
}
CharacterPose bothSides(const SidePose& left, const SidePose& right) {
    CharacterPose pose;
    pose.left = left;
    pose.right = right;
    return pose;
}
CharacterPose spine(float CharacterPose::* field, float value) {
    CharacterPose pose;
    pose.*field = value;
    return pose;
}

// The parts whose matrix differs between two sets.
std::set<Part> movedParts(const Matrices& a, const Matrices& b) {
    std::set<Part> out;
    for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
        if (!(a.at(i) == b.at(i))) {
            out.insert(static_cast<Part>(i));
        }
    }
    return out;
}

} // namespace

// ------------------------------------------------------------------ CharacterRig::create
TEST_CASE("CharacterRig::create resolves the sockets and the fifteen part meshes from the kit",
          "[game][character]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("the part meshes are the kit positions, indexed by Part; left and right share one") {
        STATIC_CHECK(CharacterRig::kPartCount == 15);
        REQUIRE(kit.load(tmp.write("rig.txt", rigKitText())));
        const std::optional<CharacterRig> rig = CharacterRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const std::array<game::AssetId, CharacterRig::kPartCount>& meshes = rig->meshes();
            const auto meshOf = [&](Part p) { return meshes.at(static_cast<std::size_t>(p)); };
            CHECK(meshOf(Part::Pelvis) == 1);
            CHECK(meshOf(Part::Chest) == 2);
            CHECK(meshOf(Part::Head) == 3);
            CHECK(meshOf(Part::UpperArmLeft) == 4);
            CHECK(meshOf(Part::ForearmLeft) == 5);
            CHECK(meshOf(Part::HandLeft) == 6);
            CHECK(meshOf(Part::UpperArmRight) == 4);
            CHECK(meshOf(Part::ForearmRight) == 5);
            CHECK(meshOf(Part::HandRight) == 6);
            CHECK(meshOf(Part::ThighLeft) == 7);
            CHECK(meshOf(Part::ShinLeft) == 8);
            CHECK(meshOf(Part::FootLeft) == 9);
            CHECK(meshOf(Part::ThighRight) == 7);
            CHECK(meshOf(Part::ShinRight) == 8);
            CHECK(meshOf(Part::FootRight) == 9);
            // The sockets came through: the head sits on the neck, on the chest, on the waist.
            checkVec(pivot(rig->pose(kOrigin), Part::Head),
                     math::Vec3(0.0F,
                                CharacterRig::kRootHeight + kSkeleton.waist.y + kSkeleton.neck.y,
                                0.0F));
        }
    }
    SECTION("a missing socket: nullopt and one line that names it") {
        REQUIRE(kit.load(tmp.write("kneeless.txt", rigKitText(" knee "))));
        CHECK_FALSE(CharacterRig::create(kit).has_value());
        // fromKit's line, and nothing added to it.
        CHECK(capture.str() == "game: runner_thigh has no 'knee' attach line\n");
    }
    SECTION("a missing part asset: nullopt and the reason names it") {
        REQUIRE(kit.load(tmp.write("handless.txt", rigKitText("", "runner_hand"))));
        CHECK_FALSE(CharacterRig::create(kit).has_value());
        // Kit::resolve's line, and nothing added to it.
        CHECK(capture.str() == "game: kit has no asset called 'runner_hand' for the character\n");
    }
    SECTION("the real kit builds a rig of nine meshes") {
        REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));
        const std::optional<CharacterRig> rig = CharacterRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const game::KitAsset* pelvis = kit.find("runner_pelvis");
            const game::KitAsset* foot = kit.find("runner_foot");
            REQUIRE(pelvis != nullptr);
            REQUIRE(foot != nullptr);
            const auto meshOf = [&](Part p) {
                return rig->meshes().at(static_cast<std::size_t>(p));
            };
            CHECK(meshOf(Part::Pelvis) == (pelvis != nullptr ? pelvis->index : 0));
            CHECK(meshOf(Part::FootLeft) == (foot != nullptr ? foot->index : 0));
            CHECK(meshOf(Part::FootRight) == meshOf(Part::FootLeft));
            const std::set<game::AssetId> distinct(rig->meshes().begin(), rig->meshes().end());
            CHECK(distinct.size() == 9);
        }
    }
}

// ------------------------------------------------------------------ CharacterSkeleton
TEST_CASE("CharacterSkeleton::fromKit reads the ten sockets of the runner",
          "[game][character][assets]") {
    Kit kit;
    CaptureStderr capture;
    REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));

    const std::optional<CharacterSkeleton> loaded = CharacterSkeleton::fromKit(kit);
    REQUIRE(loaded.has_value());
    const CharacterSkeleton skeleton =
        loaded.value_or(CharacterSkeleton{}); // value_or: tidy cannot see REQUIRE
    CHECK(skeleton.waist == kSkeleton.waist);
    CHECK(skeleton.hipLeft == kSkeleton.hipLeft);
    CHECK(skeleton.hipRight == kSkeleton.hipRight);
    CHECK(skeleton.neck == kSkeleton.neck);
    CHECK(skeleton.shoulderLeft == kSkeleton.shoulderLeft);
    CHECK(skeleton.shoulderRight == kSkeleton.shoulderRight);
    CHECK(skeleton.elbow == kSkeleton.elbow);
    CHECK(skeleton.wrist == kSkeleton.wrist);
    CHECK(skeleton.knee == kSkeleton.knee);
    CHECK(skeleton.ankle == kSkeleton.ankle);
    CHECK(capture.str().empty()); // silent on success

    // Left is -x in model space; the mirror pairs are exact.
    CHECK(skeleton.shoulderLeft.x == -skeleton.shoulderRight.x);
    CHECK(skeleton.hipLeft.x == -skeleton.hipRight.x);
    CHECK(skeleton.shoulderLeft.x < 0.0F);

    SECTION("the leg adds up to the hip height: a straight leg puts the sole on the floor") {
        // Hip to knee, knee to ankle, ankle to the lowest point of the foot's mesh.
        const game::KitAsset* foot = kit.find("runner_foot");
        REQUIRE(foot != nullptr);
        const float sole = foot != nullptr ? foot->boundsMin.y : 0.0F;
        CHECK_THAT(sole, within(-kSole));
        CHECK_THAT(-(skeleton.knee.y + skeleton.ankle.y + sole),
                   within(CharacterRig::kRootHeight, 1e-4));
    }
}

TEST_CASE("CharacterSkeleton::fromKit names each socket that is missing", "[game][character]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("a kit that was never loaded: all ten, one line each, in the struct's order") {
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == "game: runner_pelvis has no 'waist' attach line\n"
                               "game: runner_pelvis has no 'hip_l' attach line\n"
                               "game: runner_pelvis has no 'hip_r' attach line\n"
                               "game: runner_chest has no 'neck' attach line\n"
                               "game: runner_chest has no 'shoulder_l' attach line\n"
                               "game: runner_chest has no 'shoulder_r' attach line\n"
                               "game: runner_upper_arm has no 'elbow' attach line\n"
                               "game: runner_forearm has no 'wrist' attach line\n"
                               "game: runner_thigh has no 'knee' attach line\n"
                               "game: runner_shin has no 'ankle' attach line\n");
    }
    SECTION("each socket alone") {
        const auto [dropped, message] = GENERATE(table<std::string_view, std::string_view>({
            {" waist ", "game: runner_pelvis has no 'waist' attach line\n"},
            {" hip_l ", "game: runner_pelvis has no 'hip_l' attach line\n"},
            {" hip_r ", "game: runner_pelvis has no 'hip_r' attach line\n"},
            {" neck ", "game: runner_chest has no 'neck' attach line\n"},
            {" shoulder_l ", "game: runner_chest has no 'shoulder_l' attach line\n"},
            {" shoulder_r ", "game: runner_chest has no 'shoulder_r' attach line\n"},
            {" elbow ", "game: runner_upper_arm has no 'elbow' attach line\n"},
            {" wrist ", "game: runner_forearm has no 'wrist' attach line\n"},
            {" knee ", "game: runner_thigh has no 'knee' attach line\n"},
            {" ankle ", "game: runner_shin has no 'ankle' attach line\n"},
        }));
        REQUIRE(kit.load(tmp.write("one.txt", rigKitText(dropped))));
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == message);
    }
    SECTION("a socket on the wrong asset does not count") {
        // The knee belongs to the thigh: the same name on the shin is another socket.
        const std::string text =
            rigKitText(" knee ") + assetLine("spare") + "attach spare knee 0 -0.375 0\n";
        REQUIRE(kit.load(tmp.write("wrong.txt", text)));
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == "game: runner_thigh has no 'knee' attach line\n");
    }
    SECTION("all ten: the skeleton, and silence") {
        REQUIRE(kit.load(tmp.write("ten.txt", rigKitText())));
        const std::optional<CharacterSkeleton> s = CharacterSkeleton::fromKit(kit);
        REQUIRE(s.has_value());
        CHECK(s.value_or(CharacterSkeleton{}).ankle == kSkeleton.ankle);
        CHECK(s.value_or(CharacterSkeleton{}).shoulderRight == kSkeleton.shoulderRight);
        CHECK(capture.str().empty());
    }
}

// ------------------------------------------------------------------ poses as data
TEST_CASE("lerp blends every field of a pose", "[game][character]") {
    // Two poses with seventeen different values each, so a field copied from the wrong side or
    // left out shows.
    CharacterPose a;
    CharacterPose b;
    {
        std::array<float*, kPoseFields> fa{
            &a.lift,          &a.pelvis,         &a.chest,           &a.twist,       &a.head,
            &a.left.upperArm, &a.left.armSpread, &a.left.elbow,      &a.left.thigh,  &a.left.knee,
            &a.left.foot,     &a.right.upperArm, &a.right.armSpread, &a.right.elbow, &a.right.thigh,
            &a.right.knee,    &a.right.foot};
        std::array<float*, kPoseFields> fb{
            &b.lift,          &b.pelvis,         &b.chest,           &b.twist,       &b.head,
            &b.left.upperArm, &b.left.armSpread, &b.left.elbow,      &b.left.thigh,  &b.left.knee,
            &b.left.foot,     &b.right.upperArm, &b.right.armSpread, &b.right.elbow, &b.right.thigh,
            &b.right.knee,    &b.right.foot};
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            *fa.at(i) = 0.1F * static_cast<float>(i + 1);
            *fb.at(i) = -1.0F - (0.25F * static_cast<float>(i));
        }
    }
    const std::array<float, kPoseFields> from = fieldsOf(a);
    const std::array<float, kPoseFields> to = fieldsOf(b);

    SECTION("the ends are the two poses") {
        CHECK(fieldsOf(lerp(a, b, 0.0F)) == from);
        CHECK(fieldsOf(lerp(a, b, 1.0F)) == to);
    }
    SECTION("in between, each field is on the line between its two values") {
        for (const float t : {0.25F, 0.5F, 0.9F}) {
            const std::array<float, kPoseFields> mid = fieldsOf(lerp(a, b, t));
            for (std::size_t i = 0; i < kPoseFields; ++i) {
                INFO("field " << i << " at t = " << t);
                CHECK_THAT(mid.at(i), within(from.at(i) + ((to.at(i) - from.at(i)) * t)));
            }
        }
    }
    SECTION("a pose blended with itself is itself, and the default pose is all zero") {
        CHECK(fieldsOf(lerp(kRunPose, kRunPose, 0.37F)) == fieldsOf(kRunPose));
        CHECK(fieldsOf(CharacterPose{}) == std::array<float, kPoseFields>{});
    }
}

// ------------------------------------------------------------------ the standing pose
TEST_CASE("The all-zero pose stands straight with both soles on the floor", "[game][character]") {
    const CharacterRig rig = makeRig();
    const math::Vec3 feet(2.0F, 1.0F, -30.0F); // right lane, on a raised chunk
    const Matrices m = rig.pose(feet, CharacterPose{});
    const math::Vec3 hips = feet + math::Vec3(0.0F, CharacterRig::kRootHeight, 0.0F);

    SECTION("the pelvis stands kRootHeight above the feet and faces -z") {
        checkVec(pivot(m, Part::Pelvis), hips);
        // The meshes are modelled facing +z; the runner travels toward -z.
        checkVec(math::transformDirection(part(m, Part::Pelvis), math::Vec3(0.0F, 0.0F, 1.0F)),
                 math::Vec3(0.0F, 0.0F, -1.0F));
        checkVec(math::transformDirection(part(m, Part::Pelvis), math::Vec3(0.0F, 1.0F, 0.0F)),
                 math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("the spine: chest on the waist, head on the neck") {
        checkVec(pivot(m, Part::Chest), hips + kSkeleton.waist);
        checkVec(pivot(m, Part::Head), hips + kSkeleton.waist + kSkeleton.neck);
    }
    SECTION("the arms hang from the shoulders; the turn swaps left and right") {
        // After the 180-degree turn the model's left (-x) is the world's +x.
        const math::Vec3 shoulderL = hips + kSkeleton.waist + math::Vec3(0.25F, 0.37F, 0.0F);
        const math::Vec3 shoulderR = hips + kSkeleton.waist + math::Vec3(-0.25F, 0.37F, 0.0F);
        checkVec(pivot(m, Part::UpperArmLeft), shoulderL);
        checkVec(pivot(m, Part::UpperArmRight), shoulderR);
        checkVec(pivot(m, Part::ForearmLeft), shoulderL - math::Vec3(0.0F, kUpperArm, 0.0F));
        checkVec(pivot(m, Part::ForearmRight), shoulderR - math::Vec3(0.0F, kUpperArm, 0.0F));
        checkVec(pivot(m, Part::HandLeft),
                 shoulderL - math::Vec3(0.0F, kUpperArm + kForearm, 0.0F));
        checkVec(pivot(m, Part::HandRight),
                 shoulderR - math::Vec3(0.0F, kUpperArm + kForearm, 0.0F));
    }
    SECTION("the legs hang from the hips, and the soles touch the floor at `feet`.y") {
        const math::Vec3 hipL = hips + math::Vec3(0.1F, 0.0F, 0.0F);
        const math::Vec3 hipR = hips + math::Vec3(-0.1F, 0.0F, 0.0F);
        checkVec(pivot(m, Part::ThighLeft), hipL);
        checkVec(pivot(m, Part::ThighRight), hipR);
        checkVec(pivot(m, Part::ShinLeft), hipL - math::Vec3(0.0F, kThigh, 0.0F));
        checkVec(pivot(m, Part::ShinRight), hipR - math::Vec3(0.0F, kThigh, 0.0F));
        checkVec(pivot(m, Part::FootLeft), hipL - math::Vec3(0.0F, kThigh + kShin, 0.0F));
        checkVec(pivot(m, Part::FootRight), hipR - math::Vec3(0.0F, kThigh + kShin, 0.0F));
        // The done-when of M4.15a: y = 0 within 1 cm. It is exact to the float.
        const math::Vec3 sole(0.0F, -kSole, 0.0F);
        CHECK_THAT(pointOf(m, Part::FootLeft, sole).y, within(feet.y, 1e-5));
        CHECK_THAT(pointOf(m, Part::FootRight, sole).y, within(feet.y, 1e-5));
        // The toes point down the track.
        CHECK(pointOf(m, Part::FootLeft, math::Vec3(0.0F, 0.0F, kToe)).z < feet.z - 0.19F);
    }
    SECTION("pose(feet) with no step taken is the same picture") {
        REQUIRE(rig.phase() == 0.0F);
        REQUIRE(rig.jumpWeight() == 0.0F);
        CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
        CHECK(rig.pose(feet) == m);
    }
}

// ------------------------------------------------------------------ the tree
TEST_CASE("Every pose keeps the joints closed and the parts rigid", "[game][character]") {
    const CharacterRig rig = makeRig();
    const math::Vec3 feet(-2.0F, 0.5F, -77.0F);
    const auto [name, joints] = GENERATE(table<std::string_view, CharacterPose>({
        {"rest", CharacterPose{}},
        {"run", kRunPose},
        {"jump", kJumpPose},
        {"slide", kSlidePose},
    }));
    INFO("pose: " << name);
    const Matrices m = rig.pose(feet, joints);

    SECTION("a child's pivot sits on its parent's socket, whatever the angles") {
        for (const Bone& bone : kBones) {
            INFO("part " << static_cast<int>(bone.child));
            checkVec(pivot(m, bone.child), pointOf(m, bone.parent, bone.socket), 1e-4);
        }
    }
    SECTION("every part is a rigid transform: unit axes stay unit and orthogonal") {
        for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
            INFO("part " << i);
            const math::Mat4& p = m.at(i);
            const math::Vec3 x = math::transformDirection(p, math::Vec3(1.0F, 0.0F, 0.0F));
            const math::Vec3 y = math::transformDirection(p, math::Vec3(0.0F, 1.0F, 0.0F));
            const math::Vec3 z = math::transformDirection(p, math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(math::dot(x, x), within(1.0));
            CHECK_THAT(math::dot(y, y), within(1.0));
            CHECK_THAT(math::dot(z, z), within(1.0));
            CHECK_THAT(math::dot(x, y), within(0.0));
            CHECK_THAT(math::dot(y, z), within(0.0));
            // Right-handed still: a mirrored part would be drawn inside out and culled.
            CHECK_THAT(math::dot(math::cross(x, y), z), within(1.0));
            CHECK(p.at(3, 3) == 1.0F);
        }
    }
    SECTION("the pelvis is at the feet plus the root height plus the lift") {
        checkVec(pivot(m, Part::Pelvis),
                 feet + math::Vec3(0.0F, CharacterRig::kRootHeight + joints.lift, 0.0F));
    }
}

TEST_CASE("Each joint turns the way its comment says", "[game][character]") {
    // The runner faces -z: forward is -z, backward +z. Left is the world's +x after the turn.
    const CharacterRig rig = makeRig();
    const Matrices rest = rig.pose(kOrigin, CharacterPose{});
    const float angle = deg(30.0F);

    SECTION("thigh: positive swings the leg back") {
        const Matrices m = rig.pose(kOrigin, leftSide({.thigh = angle}));
        const math::Vec3 hip = pivot(m, Part::ThighLeft);
        const math::Vec3 knee = pivot(m, Part::ShinLeft);
        checkVec(knee - hip, math::Vec3(0.0F, -kThigh * std::cos(angle), kThigh * std::sin(angle)));
        CHECK(pivot(m, Part::FootLeft).z > knee.z); // the straight leg goes on behind the knee
    }
    SECTION("knee: positive folds the shin back under the thigh") {
        const Matrices m = rig.pose(kOrigin, rightSide({.knee = deg(90.0F)}));
        checkVec(pivot(m, Part::FootRight) - pivot(m, Part::ShinRight),
                 math::Vec3(0.0F, 0.0F, kShin));
        CHECK(pivot(m, Part::ShinRight) == pivot(rest, Part::ShinRight)); // the knee stays put
    }
    SECTION("foot: positive points the toe down") {
        const Matrices m = rig.pose(kOrigin, leftSide({.foot = angle}));
        const math::Vec3 toe(0.0F, 0.0F, kToe);
        CHECK(pointOf(m, Part::FootLeft, toe).y < pointOf(rest, Part::FootLeft, toe).y - 0.05F);
        CHECK(pivot(m, Part::FootLeft) == pivot(rest, Part::FootLeft));
    }
    SECTION("upper arm: positive swings the arm back") {
        const Matrices m = rig.pose(kOrigin, rightSide({.upperArm = angle}));
        checkVec(pivot(m, Part::ForearmRight) - pivot(m, Part::UpperArmRight),
                 math::Vec3(0.0F, -kUpperArm * std::cos(angle), kUpperArm * std::sin(angle)));
    }
    SECTION("elbow: negative bends, and brings the hand forward") {
        const Matrices m = rig.pose(kOrigin, leftSide({.elbow = deg(-90.0F)}));
        checkVec(pivot(m, Part::HandLeft) - pivot(m, Part::ForearmLeft),
                 math::Vec3(0.0F, 0.0F, -kForearm));
    }
    SECTION("arm spread: positive lifts each arm away from the body, mirrored") {
        const Matrices m = rig.pose(kOrigin, bothSides({.armSpread = angle}, {.armSpread = angle}));
        const math::Vec3 left = pivot(m, Part::ForearmLeft) - pivot(m, Part::UpperArmLeft);
        const math::Vec3 right = pivot(m, Part::ForearmRight) - pivot(m, Part::UpperArmRight);
        // The left arm is on the world's +x side, so away from the body is +x for it.
        checkVec(left, math::Vec3(kUpperArm * std::sin(angle), -kUpperArm * std::cos(angle), 0.0F));
        checkVec(right,
                 math::Vec3(-kUpperArm * std::sin(angle), -kUpperArm * std::cos(angle), 0.0F));
    }
    SECTION("spread first, then swing: a spread arm still swings straight back") {
        const Matrices m =
            rig.pose(kOrigin, rightSide({.upperArm = deg(90.0F), .armSpread = angle}));
        // Swung to the horizontal about its own x axis, the arm points back whatever the spread.
        checkVec(pivot(m, Part::ForearmRight) - pivot(m, Part::UpperArmRight),
                 math::Vec3(0.0F, 0.0F, kUpperArm));
    }
    SECTION("pelvis: positive leans the body forward, legs and all") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::pelvis, angle));
        const math::Vec3 hips = pivot(m, Part::Pelvis);
        CHECK(hips == pivot(rest, Part::Pelvis)); // it turns about the hips
        checkVec(pivot(m, Part::Chest) - hips, math::Vec3(0.0F, kSkeleton.waist.y * std::cos(angle),
                                                          -kSkeleton.waist.y * std::sin(angle)));
        CHECK(pivot(m, Part::ShinLeft).z > hips.z + 0.1F); // the legs swing back with it
    }
    SECTION("chest: positive leans it forward over the waist, and the pelvis stays") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::chest, angle));
        checkVec(pivot(m, Part::Head) - pivot(m, Part::Chest),
                 math::Vec3(0.0F, kSkeleton.neck.y * std::cos(angle),
                            -kSkeleton.neck.y * std::sin(angle)));
    }
    SECTION("twist: about the spine, so the head stays and the shoulders trade depth") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::twist, angle));
        CHECK_THAT(pivot(m, Part::Head).x, within(0.0));
        CHECK_THAT(pivot(m, Part::Head).z, within(0.0));
        const float depth = 0.25F * std::sin(angle);
        CHECK_THAT(pivot(m, Part::UpperArmRight).z, within(depth));
        CHECK_THAT(pivot(m, Part::UpperArmLeft).z, within(-depth));
        CHECK_THAT(pivot(m, Part::UpperArmLeft).y, within(pivot(rest, Part::UpperArmLeft).y));
    }
    SECTION("twist first, then lean: a twisted chest leans along its own front") {
        CharacterPose leanAndTwist;
        leanAndTwist.chest = angle;
        leanAndTwist.twist = deg(90.0F);
        const Matrices m = rig.pose(kOrigin, leanAndTwist);
        // Twisted a quarter turn, the chest's front is the world's x axis: the lean moves the
        // neck sideways, not down the track.
        const math::Vec3 neck = pivot(m, Part::Head) - pivot(m, Part::Chest);
        CHECK_THAT(neck.z, within(0.0));
        CHECK_THAT(std::abs(neck.x), within(kSkeleton.neck.y * std::sin(angle)));
    }
    SECTION("head: positive nods down") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::head, angle));
        const math::Vec3 gaze =
            math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
        checkVec(gaze, math::Vec3(0.0F, -std::sin(angle), -std::cos(angle)));
    }
    SECTION("lift raises the hips and everything with them") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::lift, 0.25F));
        for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
            const auto p = static_cast<Part>(i);
            checkVec(pivot(m, p), pivot(rest, p) + math::Vec3(0.0F, 0.25F, 0.0F));
        }
    }
}

TEST_CASE("A joint moves the parts below it and no other", "[game][character]") {
    const CharacterRig rig = makeRig();
    const Matrices rest = rig.pose(kOrigin, CharacterPose{});
    const float angle = deg(20.0F);
    using Parts = std::set<Part>;
    const Parts armL{Part::UpperArmLeft, Part::ForearmLeft, Part::HandLeft};
    const Parts armR{Part::UpperArmRight, Part::ForearmRight, Part::HandRight};
    const Parts legL{Part::ThighLeft, Part::ShinLeft, Part::FootLeft};
    const Parts legR{Part::ThighRight, Part::ShinRight, Part::FootRight};
    const auto moved = [&](const CharacterPose& joints) {
        return movedParts(rest, rig.pose(kOrigin, joints));
    };

    SECTION("the legs") {
        CHECK(moved(leftSide({.thigh = angle})) == legL);
        CHECK(moved(leftSide({.knee = angle})) == Parts{Part::ShinLeft, Part::FootLeft});
        CHECK(moved(leftSide({.foot = angle})) == Parts{Part::FootLeft});
        CHECK(moved(rightSide({.thigh = angle})) == legR);
        CHECK(moved(rightSide({.knee = angle})) == Parts{Part::ShinRight, Part::FootRight});
        CHECK(moved(rightSide({.foot = angle})) == Parts{Part::FootRight});
    }
    SECTION("the arms") {
        CHECK(moved(leftSide({.upperArm = angle})) == armL);
        CHECK(moved(leftSide({.armSpread = angle})) == armL);
        CHECK(moved(leftSide({.elbow = angle})) == Parts{Part::ForearmLeft, Part::HandLeft});
        CHECK(moved(rightSide({.upperArm = angle})) == armR);
        CHECK(moved(rightSide({.armSpread = angle})) == armR);
        CHECK(moved(rightSide({.elbow = angle})) == Parts{Part::ForearmRight, Part::HandRight});
    }
    SECTION("the spine") {
        Parts upper{Part::Chest, Part::Head};
        upper.insert(armL.begin(), armL.end());
        upper.insert(armR.begin(), armR.end());
        CHECK(moved(spine(&CharacterPose::head, angle)) == Parts{Part::Head});
        CHECK(moved(spine(&CharacterPose::chest, angle)) == upper);
        CHECK(moved(spine(&CharacterPose::twist, angle)) == upper);
        CHECK(moved(spine(&CharacterPose::pelvis, angle)).size() == CharacterRig::kPartCount);
        CHECK(moved(spine(&CharacterPose::lift, 0.1F)).size() == CharacterRig::kPartCount);
    }
}

// ------------------------------------------------------------------ the leg solver
TEST_CASE("solveLeg puts the ankle where it is asked to", "[game][character]") {
    SECTION("straight down at full reach: a straight leg") {
        const LegAngles leg = game::solveLeg(kThigh, kShin, 0.0F, kThigh + kShin);
        CHECK_THAT(leg.thigh, within(0.0, 1e-3));
        CHECK_THAT(leg.knee, within(0.0, 1e-3));
    }
    SECTION("under the hip and lifted: the knee folds and comes forward") {
        const LegAngles leg = game::solveLeg(kThigh, kShin, 0.0F, 0.5F);
        CHECK(leg.thigh < deg(-30.0F)); // the thigh swings forward
        CHECK(leg.knee > deg(60.0F));
        const auto [forward, down] = ankleOf(leg);
        CHECK_THAT(forward, within(0.0, 1e-4));
        CHECK_THAT(down, within(0.5, 1e-4));
    }
    SECTION("every point in reach is met, and the knee only ever bends one way") {
        for (int i = -8; i <= 8; ++i) {
            for (int j = 3; j <= 14; ++j) {
                const float forward = 0.05F * static_cast<float>(i);
                const float down = 0.05F * static_cast<float>(j);
                if (std::hypot(forward, down) > kThigh + kShin - 0.01F) {
                    continue;
                }
                INFO("forward " << forward << " down " << down);
                const LegAngles leg = game::solveLeg(kThigh, kShin, forward, down);
                const auto [gotForward, gotDown] = ankleOf(leg);
                CHECK_THAT(gotForward, within(forward, 1e-4));
                CHECK_THAT(gotDown, within(down, 1e-4));
                CHECK(leg.knee >= 0.0F);
                CHECK(leg.knee <= math::kPi);
                // The knee points forward: it is ahead of the line from the hip to the ankle.
                const float kneeForward = -kThigh * std::sin(leg.thigh);
                const float kneeDown = kThigh * std::cos(leg.thigh);
                CHECK((kneeForward * down) - (kneeDown * forward) >= -1e-5F);
            }
        }
    }
    SECTION("out of reach: a straight leg along the line to the point") {
        for (const auto& [forward, down] : {std::pair{0.6F, 0.6F}, std::pair{-0.9F, 0.3F},
                                            std::pair{0.0F, 2.0F}, std::pair{0.5F, 0.52F}}) {
            INFO("forward " << forward << " down " << down);
            const LegAngles leg = game::solveLeg(kThigh, kShin, forward, down);
            CHECK_THAT(leg.knee, within(0.0, 2e-3));
            const auto [gotForward, gotDown] = ankleOf(leg);
            const float scale = (kThigh + kShin) / std::hypot(forward, down);
            CHECK_THAT(gotForward, within(forward * scale, 1e-3));
            CHECK_THAT(gotDown, within(down * scale, 1e-3));
        }
    }
    SECTION("no point gives a NaN: the hip itself, behind it, above it") {
        for (const auto& [forward, down] :
             {std::pair{0.0F, 0.0F}, std::pair{1.0e-9F, -1.0e-9F}, std::pair{0.0F, -0.4F},
              std::pair{0.01F, 0.01F}, std::pair{-0.3F, -0.3F}, std::pair{50.0F, 0.0F}}) {
            INFO("forward " << forward << " down " << down);
            const LegAngles leg = game::solveLeg(kThigh, kShin, forward, down);
            CHECK(std::isfinite(leg.thigh));
            CHECK(std::isfinite(leg.knee));
            CHECK(leg.knee >= 0.0F);
        }
    }
    SECTION("unequal bones: the solver takes the lengths it is given") {
        const LegAngles leg = game::solveLeg(0.5F, 0.2F, 0.2F, 0.5F);
        const float forward =
            (-0.5F * std::sin(leg.thigh)) - (0.2F * std::sin(leg.thigh + leg.knee));
        const float down = (0.5F * std::cos(leg.thigh)) + (0.2F * std::cos(leg.thigh + leg.knee));
        CHECK_THAT(forward, within(0.2, 1e-4));
        CHECK_THAT(down, within(0.5, 1e-4));
    }
}

// ------------------------------------------------------------------ the phase
TEST_CASE("CharacterRig::update drives the phase by distance, not time", "[game][character]") {
    CharacterRig rig = makeRig();
    constexpr float kDt = 1.0F / 60.0F;

    SECTION("one stride is one full cycle") {
        rig.update(kDt, CharacterRig::kStrideLength / 4.0F, PlayerState::Grounded);
        CHECK_THAT(rig.phase(), within(kTau / 4.0F));
        rig.update(kDt, CharacterRig::kStrideLength / 4.0F, PlayerState::Grounded);
        CHECK_THAT(rig.phase(), within(kTau / 2.0F));
        rig.update(kDt, CharacterRig::kStrideLength / 2.0F, PlayerState::Grounded);
        CHECK_THAT(rig.phase(), within(0.0, 1e-4)); // wrapped back into [0, 2π)
    }
    SECTION("time alone does not move the legs") {
        for (int i = 0; i < 120; ++i) {
            rig.update(kDt, 0.0F, PlayerState::Grounded);
        }
        CHECK(rig.phase() == 0.0F);
    }
    SECTION("the phase freezes in the air") {
        rig.update(kDt, 0.4F, PlayerState::Grounded);
        const float before = rig.phase();
        rig.update(kDt, 0.4F, PlayerState::Airborne);
        CHECK(rig.phase() == before);
    }
    SECTION("the phase always stays in [0, 2π)") {
        for (const float step : {10.0F, 0.123F, 100.0F, -0.5F, -7.0F, 1.6F}) {
            rig.update(kDt, step, PlayerState::Grounded);
            INFO(step);
            CHECK(rig.phase() >= 0.0F);
            CHECK(rig.phase() < kTau);
        }
    }
    SECTION("at 8 m/s the runner takes about five steps a second") {
        // Two steps to a cycle. The old 1.6 m stride was ten steps a second, a blur.
        const float stepsPerSecond = 2.0F * 8.0F / CharacterRig::kStrideLength;
        CHECK(stepsPerSecond >= 4.0F);
        CHECK(stepsPerSecond <= 6.0F);
        // Counted on the rig: wraps of the phase over 2.75 cycles, so float rounding at the 2π
        // boundary cannot move the count.
        const int frames = 240;
        const float distance = 2.75F * CharacterRig::kStrideLength;
        int wraps = 0;
        float last = rig.phase();
        for (int i = 0; i < frames; ++i) {
            rig.update(kDt, distance / static_cast<float>(frames), PlayerState::Grounded);
            if (rig.phase() < last) {
                ++wraps;
            }
            last = rig.phase();
        }
        CHECK(wraps == 2);
        CHECK_THAT(rig.phase(), within(0.75F * kTau, 1e-3));
    }
}

// ------------------------------------------------------------------ standing and running
TEST_CASE("The runner stands until it moves, and eases into the run", "[game][character]") {
    CharacterRig rig = makeRig();
    const float step = 0.1F; // m, any positive distance

    SECTION("a new rig stands: the rest pose, whatever the phase says") {
        CHECK(rig.runWeight() == 0.0F);
        CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
        rig.update(0.0F, CharacterRig::kStrideLength / 3.0F, PlayerState::Grounded);
        REQUIRE(rig.phase() > 1.0F);
        CHECK(rig.runWeight() == 0.0F); // no time passed, so no blend
        CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
    }
    SECTION("the weight rises at kPoseBlend per second while the runner covers ground") {
        rig.update(0.5F / CharacterRig::kPoseBlend, step, PlayerState::Grounded);
        CHECK_THAT(rig.runWeight(), within(0.5));
        rig.update(1.0F, step, PlayerState::Grounded);
        CHECK(rig.runWeight() == 1.0F); // clamped
    }
    SECTION("it rises in the air too: a jump is still a run") {
        rig.update(0.5F / CharacterRig::kPoseBlend, step, PlayerState::Airborne);
        CHECK_THAT(rig.runWeight(), within(0.5));
    }
    SECTION("it falls when the runner stands, and clamps at 0") {
        rig.update(1.0F, step, PlayerState::Grounded);
        rig.update(0.25F / CharacterRig::kPoseBlend, 0.0F, PlayerState::Grounded);
        CHECK_THAT(rig.runWeight(), within(0.75));
        rig.update(1.0F, 0.0F, PlayerState::Grounded);
        CHECK(rig.runWeight() == 0.0F);
    }
    SECTION("half way in, every angle is half the run's") {
        CharacterRig full = makeRig();
        full.update(1.0F, step, PlayerState::Grounded);
        rig.update(0.5F / CharacterRig::kPoseBlend, step, PlayerState::Grounded);
        REQUIRE(rig.phase() == full.phase());
        const std::array<float, kPoseFields> half = fieldsOf(rig.joints());
        const std::array<float, kPoseFields> run = fieldsOf(full.joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(half.at(i), within(run.at(i) / 2.0F, 1e-5));
        }
    }
    SECTION("at 60 Hz the run is in within about 1/15 s") {
        int frames = 0;
        while (rig.runWeight() < 1.0F && frames < 60) {
            rig.update(1.0F / 60.0F, 8.0F / 60.0F, PlayerState::Grounded);
            ++frames;
        }
        CHECK(frames == 4); // ceil(60 / 15)
    }
}

// ------------------------------------------------------------------ the run cycle
TEST_CASE("A planted foot stays where it landed", "[game][character]") {
    // The done-when of M4.15b, measured in the world: the runner is moved down the track by the
    // same distance the rig is fed, and the sole of each foot is watched through its contact.
    const auto [speed, hz] = GENERATE(table<float, float>({
        {8.0F, 120.0F},  // the game's fixed step at the base speed
        {16.0F, 120.0F}, // and at the top speed
        {8.0F, 1000.0F}, // finely, so the edges of a contact are seen
        {3.0F, 60.0F},
    }));
    INFO("speed " << speed << " m/s at " << hz << " Hz");
    CharacterRig rig = runningRig();
    const float dt = 1.0F / hz;
    const float floorY = 0.5F;
    const math::Vec3 sole(0.0F, -kSole, 0.0F);

    struct Contact {
        bool open{false};
        float zMin{0.0F};
        float zMax{0.0F};
        int samples{0};
    };
    std::array<Contact, 2> feet{};
    int contacts = 0;
    double distance = 0.0;
    const double total = 6.0 * static_cast<double>(CharacterRig::kStrideLength);
    while (distance < total) {
        rig.update(dt, speed * dt, PlayerState::Grounded);
        distance += static_cast<double>(speed * dt);
        const Matrices m =
            rig.pose(math::Vec3(0.0F, floorY, static_cast<float>(-distance))); // toward -z
        const float u = rig.phase() / kTau;
        const std::array<float, 2> place{u, u < 0.5F ? u + 0.5F : u - 0.5F}; // left, right
        const std::array<Part, 2> foot{Part::FootLeft, Part::FootRight};
        for (std::size_t side = 0; side < 2; ++side) {
            Contact& contact = feet.at(side);
            // A margin of one sample at each edge: the step that crosses an edge is on neither
            // side of it.
            const float margin = (speed * dt) / CharacterRig::kStrideLength;
            const bool planted = place.at(side) > margin && place.at(side) < kContact - margin;
            if (!planted) {
                if (contact.open && contact.samples >= 2) {
                    INFO("foot " << side << ", contact with " << contact.samples << " samples");
                    // The plan allows 5 cm. The path makes it nothing but float noise.
                    CHECK(contact.zMax - contact.zMin < 0.005F);
                    ++contacts;
                }
                contact = Contact{};
                continue;
            }
            const math::Vec3 at = pointOf(m, foot.at(side), sole);
            CHECK_THAT(at.y, within(floorY, 2e-3)); // on the floor, not in it or over it
            if (!contact.open) {
                contact = Contact{.open = true, .zMin = at.z, .zMax = at.z, .samples = 0};
            }
            contact.zMin = std::min(contact.zMin, at.z);
            contact.zMax = std::max(contact.zMax, at.z);
            ++contact.samples;
        }
    }
    // Six cycles: about a dozen contacts, six a foot. At 16 m/s and 120 Hz a contact is under
    // four steps long, still enough to measure.
    CHECK(contacts >= 9);
}

TEST_CASE("The run cycle bends: straight to land, folded to swing, flat on the ground",
          "[game][character]") {
    constexpr int kSamples = 400;
    const math::Vec3 sole(0.0F, -kSole, 0.0F);

    SECTION("the knee is almost straight as the foot lands and leaves, and gives in between") {
        CHECK(runningAt(0.0F).joints().left.knee < deg(15.0F));
        CHECK(runningAt(kContact * 0.999F).joints().left.knee < deg(15.0F));
        CHECK(runningAt(kContact * 0.5F).joints().left.knee > deg(25.0F));
        // And the right leg the same, half a cycle on.
        CHECK(runningAt(0.5F).joints().right.knee < deg(15.0F));
        CHECK(runningAt(0.5F + (kContact * 0.5F)).joints().right.knee > deg(25.0F));
    }
    SECTION("the knee folds through the swing and never bends backward") {
        float deepest = 0.0F;
        for (int i = 0; i < kSamples; ++i) {
            const CharacterPose joints =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).joints();
            CHECK(joints.left.knee >= 0.0F);
            CHECK(joints.right.knee >= 0.0F);
            deepest = std::max(deepest, joints.left.knee);
        }
        CHECK(deepest > deg(80.0F));
        CHECK(deepest < deg(150.0F));
    }
    SECTION("a planted sole is level: the foot gives back what the leg turned") {
        for (const float cycles : {0.0F, kContact * 0.3F, kContact * 0.7F, kContact * 0.99F}) {
            INFO("at " << cycles << " of the cycle");
            const Matrices m = runningAt(cycles).pose(kOrigin);
            const math::Vec3 up =
                math::transformDirection(part(m, Part::FootLeft), math::Vec3(0.0F, 1.0F, 0.0F));
            checkVec(up, math::Vec3(0.0F, 1.0F, 0.0F), 1e-4);
        }
    }
    SECTION("no foot goes through the floor at any point of the cycle") {
        // The sole under the ankle, the toe and the heel of each foot.
        const std::array<math::Vec3, 3> points{sole, math::Vec3(0.0F, -kSole, kToe),
                                               math::Vec3(0.0F, -kSole, -0.088F)};
        for (int i = 0; i < kSamples; ++i) {
            const float cycles = static_cast<float>(i) / static_cast<float>(kSamples);
            INFO("at " << cycles << " of the cycle");
            const Matrices m = runningAt(cycles).pose(kOrigin);
            for (const Part foot : {Part::FootLeft, Part::FootRight}) {
                for (const math::Vec3& point : points) {
                    CHECK(pointOf(m, foot, point).y > -0.01F);
                }
            }
        }
    }
    SECTION("the swinging foot is lifted clear, by about kFootLift") {
        float highest = 0.0F;
        for (int i = 0; i < kSamples; ++i) {
            const Matrices m =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).pose(kOrigin);
            highest = std::max(highest, pointOf(m, Part::FootLeft, sole).y);
        }
        CHECK(highest > CharacterRig::kFootLift * 0.7F);
        CHECK(highest < CharacterRig::kFootLift + 0.1F);
    }
    SECTION("there is a flight phase: for part of the cycle neither foot is down") {
        STATIC_CHECK(kContact > 0.05F);
        STATIC_CHECK(kContact < 0.5F); // at 0.5 one foot lands as the other leaves
        const Matrices m = runningAt((kContact + 0.5F) / 2.0F).pose(kOrigin);
        CHECK(pointOf(m, Part::FootLeft, sole).y > 0.03F);
        CHECK(pointOf(m, Part::FootRight, sole).y > 0.03F);
    }
    SECTION("the cycle is continuous: no joint jumps, at the edges of a contact or at the wrap") {
        // The sharpest moment is a knee leaving a fully straight leg, where the bend grows like
        // a square root: about four degrees in a two-thousandth of a cycle, then gently.
        constexpr int kFine = 2000;
        std::array<float, kPoseFields> last =
            fieldsOf(runningAt(static_cast<float>(kFine - 1) / static_cast<float>(kFine)).joints());
        for (int i = 0; i < kFine; ++i) {
            const std::array<float, kPoseFields> now =
                fieldsOf(runningAt(static_cast<float>(i) / static_cast<float>(kFine)).joints());
            for (std::size_t f = 0; f < kPoseFields; ++f) {
                INFO("field " << f << " at step " << i);
                CHECK(std::isfinite(now.at(f)));
                CHECK(std::abs(now.at(f) - last.at(f)) < 0.1F);
            }
            last = now;
        }
    }
    SECTION("the right side is the left side half a cycle later") {
        for (const float cycles : {0.0F, 0.07F, 0.21F, 0.4F}) {
            INFO("at " << cycles << " of the cycle");
            const CharacterPose a = runningAt(cycles).joints();
            const CharacterPose b = runningAt(cycles + 0.5F).joints();
            CHECK_THAT(b.right.thigh, within(a.left.thigh, 1e-4));
            CHECK_THAT(b.right.knee, within(a.left.knee, 1e-4));
            CHECK_THAT(b.right.foot, within(a.left.foot, 1e-4));
            CHECK_THAT(b.right.upperArm, within(a.left.upperArm, 1e-4));
            CHECK_THAT(b.right.elbow, within(a.left.elbow, 1e-4));
            CHECK_THAT(b.twist, within(-a.twist, 1e-4)); // the chest turns the other way
            CHECK_THAT(b.lift, within(a.lift, 1e-5));    // and the hips bob twice a cycle
        }
    }
}

TEST_CASE("The upper body in the run: a lean, a level gaze, arms against the legs",
          "[game][character]") {
    constexpr int kSamples = 200;

    SECTION("the pelvis and the chest lean forward, and the head gives both back") {
        const CharacterPose joints = runningAt(0.3F).joints();
        CHECK(joints.pelvis == CharacterRig::kPelvisLean);
        CHECK(joints.chest == CharacterRig::kChestLean);
        STATIC_CHECK(CharacterRig::kPelvisLean > 0.0F);
        STATIC_CHECK(CharacterRig::kChestLean > 0.0F);
        for (int i = 0; i < kSamples; ++i) {
            const Matrices m =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).pose(kOrigin);
            // The gaze stays level: the head's forward axis has no y. Exactly none with a square
            // chest; the twist turns about a spine the pelvis has leaned, which leaves a
            // tenth of a degree at the full twist.
            const math::Vec3 gaze =
                math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(gaze.y, within(0.0, 5e-3));
            CHECK(gaze.z < -0.9F); // and down the track
            // The neck is ahead of the hips: the body leans into the run.
            CHECK(pivot(m, Part::Head).z < pivot(m, Part::Pelvis).z - 0.05F);
        }
    }
    SECTION("the hips ride low, lowest in mid-stance and highest in mid-flight") {
        STATIC_CHECK(CharacterRig::kRideHeight < 0.0F);
        STATIC_CHECK(CharacterRig::kBob > 0.0F);
        for (int i = 0; i < kSamples; ++i) {
            const float lift =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).joints().lift;
            CHECK(lift >= CharacterRig::kRideHeight - CharacterRig::kBob - 1e-5F);
            CHECK(lift <= CharacterRig::kRideHeight + CharacterRig::kBob + 1e-5F);
        }
        const float low = CharacterRig::kRideHeight - CharacterRig::kBob;
        const float high = CharacterRig::kRideHeight + CharacterRig::kBob;
        CHECK_THAT(runningAt(kContact / 2.0F).joints().lift, within(low, 1e-4));
        CHECK_THAT(runningAt(0.5F + (kContact / 2.0F)).joints().lift, within(low, 1e-4));
        CHECK_THAT(runningAt(0.25F + (kContact / 2.0F)).joints().lift, within(high, 1e-4));
    }
    SECTION("each arm swings against its own leg, and with the other one") {
        // Over a cycle: how far each ankle and each elbow is ahead of the hips, as a product
        // summed. Opposite motion sums negative.
        double leftArmLeftLeg = 0.0;
        double leftArmRightLeg = 0.0;
        double arms = 0.0;
        for (int i = 0; i < kSamples; ++i) {
            const Matrices m =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).pose(kOrigin);
            const auto ahead = [&](Part child, Part parent) {
                return static_cast<double>(pivot(m, parent).z - pivot(m, child).z); // -z is ahead
            };
            const double legL = ahead(Part::FootLeft, Part::ThighLeft);
            const double legR = ahead(Part::FootRight, Part::ThighRight);
            const double armL = ahead(Part::ForearmLeft, Part::UpperArmLeft);
            const double armR = ahead(Part::ForearmRight, Part::UpperArmRight);
            leftArmLeftLeg += armL * legL;
            leftArmRightLeg += armL * legR;
            arms += armL * armR;
        }
        CHECK(leftArmLeftLeg < 0.0);
        CHECK(leftArmRightLeg > 0.0);
        CHECK(arms < 0.0);
    }
    SECTION("the chest turns with its arms: the shoulder goes back with its elbow") {
        const float lead = kContact + 0.5F; // the left leg furthest forward, the left arm back
        const Matrices m = runningAt(lead).pose(kOrigin);
        CHECK(runningAt(lead).joints().left.upperArm > 0.0F);
        CHECK(pivot(m, Part::UpperArmLeft).z > pivot(m, Part::UpperArmRight).z); // +z is back
        CHECK_THAT(std::abs(runningAt(lead).joints().twist), within(CharacterRig::kTwist, 1e-4));
        // A quarter of a cycle on, the chest is square.
        CHECK_THAT(runningAt(lead + 0.25F).joints().twist, within(0.0, 1e-4));
    }
    SECTION("the elbows stay bent, closing as the arm comes forward") {
        float forwardElbow = 0.0F;
        float backElbow = 0.0F;
        for (int i = 0; i < kSamples; ++i) {
            const CharacterPose joints =
                runningAt(static_cast<float>(i) / static_cast<float>(kSamples)).joints();
            for (const SidePose* side : {&joints.left, &joints.right}) {
                CHECK(side->elbow < deg(-45.0F));
                CHECK(side->elbow > deg(-110.0F));
                CHECK_THAT(side->armSpread, within(CharacterRig::kArmSpread));
                CHECK(std::abs(side->upperArm) <= CharacterRig::kArmSwing + 1e-5F);
            }
            if (joints.left.upperArm < -0.9F * CharacterRig::kArmSwing) {
                forwardElbow = joints.left.elbow;
            }
            if (joints.left.upperArm > 0.9F * CharacterRig::kArmSwing) {
                backElbow = joints.left.elbow;
            }
        }
        CHECK(forwardElbow < CharacterRig::kElbowBend);
        CHECK(backElbow > CharacterRig::kElbowBend);
    }
    SECTION("pose(feet) is the tree walked with joints()") {
        const CharacterRig rig = runningAt(0.37F);
        CHECK(rig.pose(kOrigin) == rig.pose(kOrigin, rig.joints()));
    }
}

// ------------------------------------------------------------------ the jump pose
TEST_CASE("CharacterRig blends into the jump pose in the air and back on the ground",
          "[game][character]") {
    CharacterRig rig = runningAt(0.3F);
    const math::Vec3 feet(0.0F, 0.0F, 0.0F);
    REQUIRE(rig.jumpWeight() == 0.0F);
    REQUIRE(rig.runWeight() == 1.0F);

    SECTION("the weight ramps at kPoseBlend per second and clamps at 1") {
        rig.update(0.5F / CharacterRig::kPoseBlend, 0.0F, PlayerState::Airborne);
        CHECK_THAT(rig.jumpWeight(), within(0.5));
        rig.update(1.0F, 0.0F, PlayerState::Airborne);
        CHECK(rig.jumpWeight() == 1.0F);
        rig.update(0.25F / CharacterRig::kPoseBlend, 0.0F, PlayerState::Grounded);
        CHECK_THAT(rig.jumpWeight(), within(0.75));
        rig.update(1.0F, 0.0F, PlayerState::Grounded);
        CHECK(rig.jumpWeight() == 0.0F);
    }
    SECTION("at a 60 Hz frame rate the pose settles within about 1/15 s") {
        int frames = 0;
        while (rig.jumpWeight() < 1.0F && frames < 60) {
            rig.update(1.0F / 60.0F, 8.0F / 60.0F, PlayerState::Airborne);
            ++frames;
        }
        CHECK(frames == 4); // ceil(60 / 15)
    }
    SECTION("at weight 1 every joint is straight whatever the phase: the rest pose") {
        rig.update(1.0F, 0.1F, PlayerState::Airborne);
        REQUIRE(rig.runWeight() == 1.0F); // still running, under the jump
        CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
        CHECK(rig.pose(feet) == rig.pose(feet, CharacterPose{}));
    }
    SECTION("half way every angle is half the run's, the lift too") {
        const std::array<float, kPoseFields> run = fieldsOf(rig.joints());
        rig.update(0.5F / CharacterRig::kPoseBlend, 0.1F, PlayerState::Airborne);
        const std::array<float, kPoseFields> half = fieldsOf(rig.joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(half.at(i), within(run.at(i) / 2.0F, 1e-5));
        }
    }
    SECTION("the feet stay at `feet` while airborne: the jump height comes from the player") {
        rig.update(1.0F, 0.1F, PlayerState::Airborne);
        const math::Vec3 up(0.0F, 0.7F, -40.0F);
        const Matrices m = rig.pose(up);
        checkVec(pivot(m, Part::Pelvis), up + math::Vec3(0.0F, CharacterRig::kRootHeight, 0.0F));
        CHECK_THAT(pointOf(m, Part::FootLeft, math::Vec3(0.0F, -kSole, 0.0F)).y, within(up.y));
    }
}

TEST_CASE("CharacterRig::reset returns to phase 0, standing", "[game][character]") {
    CharacterRig rig = runningAt(0.2F);
    rig.update(1.0F, 0.1F, PlayerState::Airborne);
    REQUIRE(rig.phase() > 0.0F);
    REQUIRE(rig.jumpWeight() == 1.0F);
    REQUIRE(rig.runWeight() == 1.0F);

    rig.reset();
    CHECK(rig.phase() == 0.0F);
    CHECK(rig.jumpWeight() == 0.0F);
    CHECK(rig.runWeight() == 0.0F);
    CHECK(rig.pose(kOrigin) == makeRig().pose(kOrigin));
    CHECK(rig.pose(kOrigin) == rig.pose(kOrigin, CharacterPose{}));
}

// ------------------------------------------------------------------ per frame cost
TEST_CASE("CharacterRig::update, joints, pose and lerp never allocate", "[game][character]") {
    CharacterRig rig = runningRig();
    const math::Vec3 feet(-2.0F, 0.0F, -12.0F);

    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        rig.update(1.0F / 60.0F, 0.15F,
                   i % 90 < 30 ? PlayerState::Airborne : PlayerState::Grounded);
        const CharacterPose joints = rig.joints();
        const Matrices m = rig.pose(feet);
        const Matrices bent = rig.pose(feet, lerp(joints, kRunPose, 0.5F));
        const LegAngles leg = game::solveLeg(kThigh, kShin, 0.1F, 0.6F);
        CHECK(leg.knee > 0.0F);
        CHECK(m.at(0).at(3, 3) == 1.0F);
        CHECK(bent.at(14).at(3, 3) == 1.0F);
    }
    CHECK(g_allocations == before);
}
