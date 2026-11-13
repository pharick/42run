// M3.3, M4.15a-c, M4.15e: the character rig - sockets from kit.txt, a pose as joint angles, the
// tree that turns a pose into fifteen part matrices, two-bone leg IK, a distance-driven run cycle
// whose planted foot does not slip, the jump's launch, tuck and reach, the hips' dip on take-off
// and landing, the lean into a lane change, and the fall after a crash: four beats on a clock,
// then a breath that goes on. Pure math, no GL.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh_data.hpp"
#include "engine/obj.hpp"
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
#include <vector>

namespace fs = std::filesystem;
using Catch::Matchers::WithinAbs;
using game::CharacterMotion;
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

// Every field of a pose in declaration order: twenty floats. A field added to either struct
// changes the size and stops the build here, before a test can forget it.
constexpr std::size_t kPoseFields = 20;
static_assert(sizeof(SidePose) == 6 * sizeof(float));
static_assert(sizeof(CharacterPose) == kPoseFields * sizeof(float));
std::array<float, kPoseFields> fieldsOf(const CharacterPose& p) {
    return {p.lift,          p.shift,          p.pelvis,         p.chest,
            p.twist,         p.roll,           p.head,           p.headRoll,
            p.left.upperArm, p.left.armSpread, p.left.elbow,     p.left.thigh,
            p.left.knee,     p.left.foot,      p.right.upperArm, p.right.armSpread,
            p.right.elbow,   p.right.thigh,    p.right.knee,     p.right.foot};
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
    rig.update(1.0F, {.distance = 1.0e-6F, .state = PlayerState::Grounded});
    return rig;
}

// A running rig `cycles` of a cycle on: no time passes, so only the phase moves.
CharacterRig runningAt(float cycles) {
    CharacterRig rig = runningRig();
    rig.update(0.0F,
               {.distance = CharacterRig::kStrideLength * cycles, .state = PlayerState::Grounded});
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
    // Two poses with twenty different values each, so a field copied from the wrong side or
    // left out shows.
    CharacterPose a;
    CharacterPose b;
    {
        const auto pointers = [](CharacterPose& p) {
            return std::array<float*, kPoseFields>{
                &p.lift,          &p.shift,          &p.pelvis,         &p.chest,
                &p.twist,         &p.roll,           &p.head,           &p.headRoll,
                &p.left.upperArm, &p.left.armSpread, &p.left.elbow,     &p.left.thigh,
                &p.left.knee,     &p.left.foot,      &p.right.upperArm, &p.right.armSpread,
                &p.right.elbow,   &p.right.thigh,    &p.right.knee,     &p.right.foot};
        };
        const std::array<float*, kPoseFields> fa = pointers(a);
        const std::array<float*, kPoseFields> fb = pointers(b);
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
    SECTION("roll: positive leans the chest toward +x, the runner's right, from the waist") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::roll, angle));
        checkVec(pivot(m, Part::Head) - pivot(m, Part::Chest),
                 math::Vec3(kSkeleton.neck.y * std::sin(angle), kSkeleton.neck.y * std::cos(angle),
                            0.0F));
        CHECK(pivot(m, Part::Chest) == pivot(rest, Part::Chest)); // it turns about the waist
        CHECK(pivot(m, Part::ThighLeft) == pivot(rest, Part::ThighLeft)); // the legs stay
    }
    SECTION("roll first, then twist and lean: the lean into a turn is about the track's axis") {
        CharacterPose leaned;
        leaned.twist = deg(40.0F);
        leaned.chest = deg(15.0F);
        const math::Vec3 up(0.0F, 1.0F, 0.0F);
        const math::Vec3 before =
            math::transformDirection(part(rig.pose(kOrigin, leaned), Part::Chest), up);
        leaned.roll = angle;
        const math::Vec3 after =
            math::transformDirection(part(rig.pose(kOrigin, leaned), Part::Chest), up);
        // Whatever the chest does on top, the roll turns it about z: (x, y) swing toward +x by
        // the angle and z is left alone.
        CHECK_THAT(after.z, within(before.z));
        CHECK_THAT(after.x, within((before.x * std::cos(angle)) + (before.y * std::sin(angle))));
        CHECK_THAT(after.y, within((before.y * std::cos(angle)) - (before.x * std::sin(angle))));
    }
    SECTION("head roll: positive tips the head toward +x, about the neck") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::headRoll, angle));
        const math::Vec3 up =
            math::transformDirection(part(m, Part::Head), math::Vec3(0.0F, 1.0F, 0.0F));
        checkVec(up, math::Vec3(std::sin(angle), std::cos(angle), 0.0F));
        CHECK(pivot(m, Part::Head) == pivot(rest, Part::Head));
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
    SECTION("shift takes the hips back, toward +z and away from what is ahead, and all with them") {
        const Matrices m = rig.pose(kOrigin, spine(&CharacterPose::shift, 0.4F));
        for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
            const auto p = static_cast<Part>(i);
            checkVec(pivot(m, p), pivot(rest, p) + math::Vec3(0.0F, 0.0F, 0.4F));
        }
        // The runner faces -z, so +z is behind it: the nose stays where it pointed.
        checkVec(math::transformDirection(part(m, Part::Pelvis), math::Vec3(0.0F, 0.0F, 1.0F)),
                 math::Vec3(0.0F, 0.0F, -1.0F));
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
        CHECK(moved(spine(&CharacterPose::headRoll, angle)) == Parts{Part::Head});
        CHECK(moved(spine(&CharacterPose::roll, angle)) == upper);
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
        rig.update(
            kDt, {.distance = CharacterRig::kStrideLength / 4.0F, .state = PlayerState::Grounded});
        CHECK_THAT(rig.phase(), within(kTau / 4.0F));
        rig.update(
            kDt, {.distance = CharacterRig::kStrideLength / 4.0F, .state = PlayerState::Grounded});
        CHECK_THAT(rig.phase(), within(kTau / 2.0F));
        rig.update(
            kDt, {.distance = CharacterRig::kStrideLength / 2.0F, .state = PlayerState::Grounded});
        CHECK_THAT(rig.phase(), within(0.0, 1e-4)); // wrapped back into [0, 2π)
    }
    SECTION("time alone does not move the legs") {
        for (int i = 0; i < 120; ++i) {
            rig.update(kDt, {.distance = 0.0F, .state = PlayerState::Grounded});
        }
        CHECK(rig.phase() == 0.0F);
    }
    SECTION("the phase freezes in the air") {
        rig.update(kDt, {.distance = 0.4F, .state = PlayerState::Grounded});
        const float before = rig.phase();
        rig.update(kDt, {.distance = 0.4F, .state = PlayerState::Airborne});
        CHECK(rig.phase() == before);
    }
    SECTION("the phase always stays in [0, 2π)") {
        for (const float step : {10.0F, 0.123F, 100.0F, -0.5F, -7.0F, 1.6F}) {
            rig.update(kDt, {.distance = step, .state = PlayerState::Grounded});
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
            rig.update(kDt, {.distance = distance / static_cast<float>(frames),
                             .state = PlayerState::Grounded});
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
        rig.update(
            0.0F, {.distance = CharacterRig::kStrideLength / 3.0F, .state = PlayerState::Grounded});
        REQUIRE(rig.phase() > 1.0F);
        CHECK(rig.runWeight() == 0.0F); // no time passed, so no blend
        CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
    }
    SECTION("the weight rises at kPoseBlend per second while the runner covers ground") {
        rig.update(0.5F / CharacterRig::kPoseBlend,
                   {.distance = step, .state = PlayerState::Grounded});
        CHECK_THAT(rig.runWeight(), within(0.5));
        rig.update(1.0F, {.distance = step, .state = PlayerState::Grounded});
        CHECK(rig.runWeight() == 1.0F); // clamped
    }
    SECTION("it rises in the air too: a jump is still a run") {
        rig.update(0.5F / CharacterRig::kPoseBlend,
                   {.distance = step, .state = PlayerState::Airborne});
        CHECK_THAT(rig.runWeight(), within(0.5));
    }
    SECTION("it falls when the runner stands, and clamps at 0") {
        rig.update(1.0F, {.distance = step, .state = PlayerState::Grounded});
        rig.update(0.25F / CharacterRig::kPoseBlend,
                   {.distance = 0.0F, .state = PlayerState::Grounded});
        CHECK_THAT(rig.runWeight(), within(0.75));
        rig.update(1.0F, {.distance = 0.0F, .state = PlayerState::Grounded});
        CHECK(rig.runWeight() == 0.0F);
    }
    SECTION("half way in, every angle is half the run's") {
        CharacterRig full = makeRig();
        full.update(1.0F, {.distance = step, .state = PlayerState::Grounded});
        rig.update(0.5F / CharacterRig::kPoseBlend,
                   {.distance = step, .state = PlayerState::Grounded});
        REQUIRE(rig.phase() == full.phase());
        const std::array<float, kPoseFields> half = fieldsOf(rig.joints());
        const std::array<float, kPoseFields> run = fieldsOf(full.joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(half.at(i), within(run.at(i) / 2.0F, 1e-5));
        }
    }
    SECTION("the blend goes through the S-curve: a quarter of the way in is under a sixth") {
        CharacterRig full = makeRig();
        full.update(1.0F, {.distance = step, .state = PlayerState::Grounded});
        rig.update(0.25F / CharacterRig::kPoseBlend,
                   {.distance = step, .state = PlayerState::Grounded});
        REQUIRE(rig.phase() == full.phase());
        CHECK_THAT(rig.runWeight(), within(0.25));
        const std::array<float, kPoseFields> quarter = fieldsOf(rig.joints());
        const std::array<float, kPoseFields> run = fieldsOf(full.joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(quarter.at(i), within(run.at(i) * 0.15625F, 1e-5)); // smoothstep(0.25)
        }
    }
    SECTION("at 60 Hz the run is in within about 1/15 s") {
        int frames = 0;
        while (rig.runWeight() < 1.0F && frames < 60) {
            rig.update(1.0F / 60.0F, {.distance = 8.0F / 60.0F, .state = PlayerState::Grounded});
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
        {8.0F, 120.0F}, // the game's fixed step at the base speed
        // The top speed, sampled finely: at 120 Hz a contact there is under four steps long, too
        // few to tell a slide from rounding, and how many were usable differed by platform.
        {16.0F, 1000.0F},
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
        rig.update(dt, {.distance = speed * dt, .state = PlayerState::Grounded});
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
    // Six cycles: about a dozen contacts, six a foot, each at least five samples long.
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

// ------------------------------------------------------------------ the jump
namespace {

// The game's default jump, flat ground: 0.6 s from take-off to landing, 1.25 m at the apex.
constexpr float kJumpTime = 0.6F;
constexpr float kJumpHeight = 1.25F;
constexpr float kRunSpeed = 8.0F;

// The height of the feet point `t` seconds into the jump; 0 outside it.
float jumpY(float t) {
    const float s = t / kJumpTime;
    return (s > 0.0F && s < 1.0F) ? 4.0F * kJumpHeight * s * (1.0F - s) : 0.0F;
}

// One airborne step `t` seconds into the jump: the vertical speed falls evenly from the
// take-off speed to its opposite.
CharacterMotion airStep(float t, float dt) {
    return {.distance = kRunSpeed * dt,
            .rise = 1.0F - (2.0F * t / kJumpTime),
            .state = PlayerState::Airborne};
}

CharacterMotion groundStep(float dt) {
    return {.distance = kRunSpeed * dt, .state = PlayerState::Grounded};
}

// Steps `rig` through the whole jump at `hz` and calls `each(t)` after every airborne step.
template <typename Each>
void fly(CharacterRig& rig, float hz, Each each) {
    const float dt = 1.0F / hz;
    const int steps = static_cast<int>(std::lround(kJumpTime * hz));
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) * dt;
        rig.update(dt, airStep(t, dt));
        each(t);
    }
}

} // namespace

TEST_CASE("The jump weight ramps in the air and back on the ground", "[game][character]") {
    CharacterRig rig = runningAt(0.3F);
    REQUIRE(rig.jumpWeight() == 0.0F);
    REQUIRE(rig.runWeight() == 1.0F);

    SECTION("at kPoseBlend per second, clamped at both ends") {
        rig.update(0.5F / CharacterRig::kPoseBlend, {.state = PlayerState::Airborne});
        CHECK_THAT(rig.jumpWeight(), within(0.5));
        rig.update(1.0F, {.state = PlayerState::Airborne});
        CHECK(rig.jumpWeight() == 1.0F);
        rig.update(0.25F / CharacterRig::kPoseBlend, {.state = PlayerState::Grounded});
        CHECK_THAT(rig.jumpWeight(), within(0.75));
        rig.update(1.0F, {.state = PlayerState::Grounded});
        CHECK(rig.jumpWeight() == 0.0F);
    }
    SECTION("the blend into the jump goes through the S-curve too") {
        // From standing, so the pose under the jump is all zero, and on the arms and the chest,
        // which the hips' dip does not touch: a quarter of the way in shows under a sixth of
        // the jump's pose, where a straight line would show a quarter.
        CharacterRig full = makeRig();
        full.update(1.0F, {.state = PlayerState::Airborne});
        CharacterRig quarter = makeRig();
        quarter.update(0.25F / CharacterRig::kPoseBlend, {.state = PlayerState::Airborne});
        REQUIRE_THAT(quarter.jumpWeight(), within(0.25));
        const CharacterPose all = full.joints();
        const CharacterPose some = quarter.joints();
        REQUIRE(std::abs(all.left.upperArm) > deg(5.0F));
        REQUIRE(std::abs(all.chest) > deg(5.0F));
        CHECK_THAT(some.left.upperArm, within(all.left.upperArm * 0.15625F, 1e-5));
        CHECK_THAT(some.right.elbow, within(all.right.elbow * 0.15625F, 1e-5));
        CHECK_THAT(some.chest, within(all.chest * 0.15625F, 1e-5));
    }
    SECTION("at a 60 Hz frame rate the pose settles within about 1/15 s") {
        int frames = 0;
        while (rig.jumpWeight() < 1.0F && frames < 60) {
            rig.update(1.0F / 60.0F, airStep(static_cast<float>(frames) / 60.0F, 1.0F / 60.0F));
            ++frames;
        }
        CHECK(frames == 4); // ceil(60 / 15)
    }
}

TEST_CASE("A jump in beats: the legs push, tuck at the apex and reach for the ground",
          "[game][character]") {
    CharacterRig rig = runningAt(0.3F);
    const math::Vec3 sole(0.0F, -kSole, 0.0F);
    // The soles above the feet point, which the player's jump carries: left, right.
    const auto soles = [&](const CharacterRig& r) {
        const Matrices m = r.pose(kOrigin);
        return std::pair{pointOf(m, Part::FootLeft, sole).y, pointOf(m, Part::FootRight, sole).y};
    };

    SECTION("at the apex the knees are drawn up and the feet are off the feet point") {
        fly(rig, 120.0F, [&](float t) {
            if (std::abs(t - (kJumpTime / 2.0F)) > 0.003F) {
                return;
            }
            REQUIRE(rig.jumpWeight() == 1.0F);
            const CharacterPose joints = rig.joints();
            CHECK(joints.left.knee > deg(70.0F));
            CHECK(joints.right.knee > deg(70.0F));
            CHECK(joints.left.thigh < deg(-30.0F)); // the thighs come forward
            const auto [left, right] = soles(rig);
            CHECK(left > 0.1F);
            CHECK(right > 0.1F);
            // Not by much: the picture must not promise more clearance than the collision box
            // gives, which stands on the feet point.
            CHECK(left < 0.35F);
            CHECK(right < 0.35F);
            CHECK(std::abs(left - right) > 0.03F); // one knee ahead of the other, not a block
        });
    }
    SECTION("coming down the legs open and the soles are back at the feet point") {
        fly(rig, 120.0F, [](float) {});
        const CharacterPose joints = rig.joints();
        CHECK(joints.left.knee < deg(60.0F));
        CHECK(joints.right.knee < deg(60.0F));
        CHECK(joints.left.knee > deg(3.0F)); // a little bent, to take the ground
        // And reaching forward for it, not trailing as they do when they push off.
        const Matrices m = rig.pose(kOrigin);
        CHECK(pivot(m, Part::FootLeft).z < pivot(m, Part::Pelvis).z - 0.05F);
        const auto [left, right] = soles(rig);
        CHECK_THAT(left, within(0.0, 0.04));
        CHECK_THAT(right, within(0.0, 0.04));
    }
    SECTION("the knees fold on the way up and open on the way down") {
        float early = 0.0F;
        float top = 0.0F;
        float late = 0.0F;
        fly(rig, 120.0F, [&](float t) {
            const float knee = rig.joints().left.knee;
            if (std::abs(t - 0.1F) < 0.003F) {
                early = knee;
            }
            if (std::abs(t - 0.3F) < 0.003F) {
                top = knee;
            }
            if (std::abs(t - 0.55F) < 0.003F) {
                late = knee;
            }
        });
        CHECK(early < top);
        CHECK(late < top);
        CHECK(top - early > deg(15.0F));
        CHECK(top - late > deg(15.0F));
    }
    SECTION("no foot goes under the floor, from take-off to well after landing") {
        const std::array<math::Vec3, 3> points{sole, math::Vec3(0.0F, -kSole, kToe),
                                               math::Vec3(0.0F, -kSole, -0.088F)};
        // `slack` is how far under the floor a point may be, m.
        const auto check = [&](float t, float slack) {
            INFO("at " << t << " s");
            const Matrices m = rig.pose(math::Vec3(0.0F, jumpY(t), 0.0F));
            for (const Part foot : {Part::FootLeft, Part::FootRight}) {
                for (const math::Vec3& point : points) {
                    CHECK(pointOf(m, foot, point).y > -slack);
                }
            }
        };
        fly(rig, 120.0F, [&](float t) { check(t, 0.01F); });
        for (int i = 1; i <= 60; ++i) {
            rig.update(1.0F / 120.0F, groundStep(1.0F / 120.0F));
            // For the fifteenth of a second the air pose blends into the run, the two are mixed
            // angle by angle, and a leg between two bent poses is a little longer than either:
            // a toe or a heel is up to 2 cm in the floor for three steps. After that, none.
            const bool blending = rig.jumpWeight() > 0.0F;
            check(kJumpTime + (static_cast<float>(i) / 120.0F), blending ? 0.02F : 0.01F);
        }
    }
    SECTION("the whole jump is continuous, and its first step is gentle") {
        std::array<float, kPoseFields> last = fieldsOf(rig.joints());
        float firstStep = -1.0F;
        float largest = 0.0F;
        const auto watch = [&](float) {
            const std::array<float, kPoseFields> now = fieldsOf(rig.joints());
            float change = 0.0F;
            for (std::size_t f = 0; f < kPoseFields; ++f) {
                CHECK(std::isfinite(now.at(f)));
                change = std::max(change, std::abs(now.at(f) - last.at(f)));
            }
            if (firstStep < 0.0F) {
                firstStep = change;
            }
            largest = std::max(largest, change);
            last = now;
        };
        fly(rig, 120.0F, watch);
        for (int i = 0; i < 60; ++i) {
            rig.update(1.0F / 120.0F, groundStep(1.0F / 120.0F));
            watch(0.0F);
        }
        // A straight-line blend would move a joint an eighth of the way in the first 120 Hz
        // step. Through the S-curve the first step is far smaller than the fastest one.
        CHECK(largest < 0.45F);
        CHECK(firstStep < 0.35F * largest);
    }
    SECTION("the gaze stays level through the air") {
        fly(rig, 60.0F, [&](float t) {
            if (t < 0.1F) {
                return; // while the run's twist is still blending out
            }
            const math::Vec3 gaze = math::transformDirection(part(rig.pose(kOrigin), Part::Head),
                                                             math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(gaze.y, within(0.0, 1e-4));
        });
    }
    SECTION("the pose in the air is the jump's alone: the stride left behind does not show") {
        CharacterRig other = runningAt(0.8F);
        fly(rig, 120.0F, [](float) {});
        fly(other, 120.0F, [](float) {});
        REQUIRE(rig.phase() != other.phase());
        const std::array<float, kPoseFields> a = fieldsOf(rig.joints());
        const std::array<float, kPoseFields> b = fieldsOf(other.joints());
        for (std::size_t f = 0; f < kPoseFields; ++f) {
            INFO("field " << f);
            CHECK_THAT(a.at(f), within(b.at(f), 1e-5));
        }
    }
    SECTION("a vertical speed past the take-off speed is held at the ends") {
        CharacterRig steep = runningAt(0.3F);
        rig.update(1.0F, {.distance = 0.1F, .rise = -1.0F, .state = PlayerState::Airborne});
        steep.update(1.0F, {.distance = 0.1F, .rise = -3.0F, .state = PlayerState::Airborne});
        CHECK(fieldsOf(rig.joints()) == fieldsOf(steep.joints()));
    }
    SECTION("the phase waits in the air and the feet point is the caller's") {
        const float before = rig.phase();
        fly(rig, 120.0F, [](float) {});
        CHECK(rig.phase() == before);
        const math::Vec3 up(0.0F, 0.7F, -40.0F);
        const Matrices m = rig.pose(up);
        CHECK_THAT(pivot(m, Part::Pelvis).x, within(up.x));
        CHECK_THAT(pivot(m, Part::Pelvis).z, within(up.z));
        CHECK_THAT(pivot(m, Part::Pelvis).y,
                   within(up.y + CharacterRig::kRootHeight + rig.joints().lift));
    }
}

TEST_CASE("The hips dip on take-off and on landing, and a spring brings them back",
          "[game][character]") {
    STATIC_CHECK(CharacterRig::kTakeoffDip > 0.0F);
    STATIC_CHECK(CharacterRig::kLandingDip > CharacterRig::kTakeoffDip);
    // The time of a dip's peak after its push, and a whole number of 120 Hz steps.
    const float peakTime = 1.0F / CharacterRig::kDipRate;
    const int peakSteps = static_cast<int>(std::lround(peakTime * 120.0F));
    REQUIRE_THAT(static_cast<float>(peakSteps) / 120.0F, within(peakTime, 1e-6));

    SECTION("landing: the hips drop by kLandingDip under the run, and are back in a fifth of a "
            "second") {
        // Two runners in step. One jumps and lands; the other ran on the spot of the cycle the
        // first one froze at. Past the blend back to the run, the hips differ by the dip alone.
        CharacterRig jumper = runningAt(0.3F);
        CharacterRig runner = runningAt(0.3F);
        fly(jumper, 120.0F, [](float) {});
        const float dt = 1.0F / 120.0F;
        float deepest = 0.0F;
        for (int i = 1; i <= 60; ++i) {
            jumper.update(dt, groundStep(dt));
            runner.update(dt, groundStep(dt));
            REQUIRE_THAT(jumper.phase(), within(runner.phase(), 1e-4));
            const float dip = runner.joints().lift - jumper.joints().lift;
            if (jumper.jumpWeight() > 0.0F) {
                continue; // still blending out of the air
            }
            INFO("step " << i);
            CHECK(dip > -1e-5F); // the hips never bounce above the run
            deepest = std::max(deepest, dip);
            if (i >= 30) {
                CHECK(dip < 0.006F); // a quarter of a second on: a tenth of the dip is left
            }
        }
        // The blend out of the air takes 8 steps, the peak is at 4: the deepest seen is past
        // it, still most of the dip.
        CHECK(deepest > 0.5F * CharacterRig::kLandingDip);
        CHECK(deepest <= CharacterRig::kLandingDip + 1e-4F);
    }
    SECTION("landing, measured at its peak on a standing runner") {
        // Standing, the pose under the jump is the rest pose, so the dip shows through the
        // blend alone: land, and the run pose's lift is not in the way.
        CharacterRig rig = makeRig();
        rig.update(1.0F, {.rise = -1.0F, .state = PlayerState::Airborne});
        rig.update(1.0F,
                   {.rise = -1.0F, .state = PlayerState::Airborne}); // the take-off dip is gone
        const float airLift = rig.joints().lift;
        const float dt = 1.0F / 120.0F;
        for (int i = 0; i < peakSteps; ++i) {
            rig.update(dt, {.state = PlayerState::Grounded});
        }
        // Standing has no lift; the share of the air pose still blended in carries the dip.
        const float weight = math::smoothstep(rig.jumpWeight());
        REQUIRE(weight > 0.2F);
        CHECK_THAT(rig.joints().lift, within(weight * (airLift - CharacterRig::kLandingDip), 2e-4));
    }
    SECTION("take-off: a smaller dip at the start of the jump") {
        // Held at the apex pose: once the dip has gone, the lift is the tuck's own.
        CharacterRig rig = makeRig();
        CharacterRig settled = makeRig();
        settled.update(2.0F, {.state = PlayerState::Airborne});
        settled.update(2.0F, {.state = PlayerState::Airborne});
        const float tuckLift = settled.joints().lift;
        const float dt = 1.0F / 120.0F;
        for (int i = 0; i < peakSteps; ++i) {
            rig.update(dt, {.state = PlayerState::Airborne});
        }
        const float weight = math::smoothstep(rig.jumpWeight());
        CHECK_THAT(rig.joints().lift,
                   within(weight * (tuckLift - CharacterRig::kTakeoffDip), 2e-4));
    }
    SECTION("a dip bends the planted knee: the foot stays on its spot") {
        // Two runners in step again, landing with the left foot just down, and creeping on so
        // that foot stays planted while the blend out of the air ends.
        CharacterRig jumper = runningAt(0.02F);
        CharacterRig runner = runningAt(0.02F);
        fly(jumper, 120.0F, [](float) {});
        const float dt = 1.0F / 120.0F;
        const CharacterMotion creep{.distance = 0.01F, .state = PlayerState::Grounded};
        for (int i = 0; i < 9; ++i) {
            jumper.update(dt, creep);
            runner.update(dt, creep);
        }
        REQUIRE(jumper.jumpWeight() == 0.0F);
        REQUIRE(jumper.runWeight() == 1.0F);
        REQUIRE(jumper.phase() / kTau < kContact); // the left foot is still down
        CHECK(jumper.joints().lift < runner.joints().lift - 0.005F);
        CHECK(jumper.joints().left.knee > runner.joints().left.knee + deg(2.0F));
        const math::Vec3 sole(0.0F, -kSole, 0.0F);
        CHECK_THAT(pointOf(jumper.pose(kOrigin), Part::FootLeft, sole).y, within(0.0, 2e-3));
    }
    SECTION("the same landing at 30, 60, 120 and 144 frames a second") {
        // A sixth and a third of a second after touching down: times all four rates reach in
        // whole steps.
        const auto landed = [](float hz, float seconds) {
            CharacterRig rig = runningAt(0.3F);
            rig.update(1.0F, {.distance = 0.1F, .rise = -1.0F, .state = PlayerState::Airborne});
            const float dt = 1.0F / hz;
            const int steps = static_cast<int>(std::lround(seconds * hz));
            for (int i = 0; i < steps; ++i) {
                rig.update(dt, groundStep(dt));
            }
            return fieldsOf(rig.joints());
        };
        for (const float seconds : {1.0F / 6.0F, 1.0F / 3.0F}) {
            const std::array<float, kPoseFields> at30 = landed(30.0F, seconds);
            for (const float hz : {60.0F, 120.0F, 144.0F}) {
                const std::array<float, kPoseFields> other = landed(hz, seconds);
                for (std::size_t f = 0; f < kPoseFields; ++f) {
                    INFO(hz << " Hz, " << seconds << " s, field " << f);
                    CHECK_THAT(other.at(f), within(at30.at(f), 2e-3));
                }
            }
        }
    }
}

// ------------------------------------------------------------------ the lean
TEST_CASE("A lane change leans the chest into it, and the head follows", "[game][character]") {
    CharacterRig rig = runningRig();
    const float dt = 1.0F / 120.0F;
    const auto sideways = [](float speed, float step) {
        return CharacterMotion{
            .distance = kRunSpeed * step, .lateralSpeed = speed, .state = PlayerState::Grounded};
    };

    SECTION("a steady sideways speed holds the full lean, toward the side it moves") {
        for (int i = 0; i < 120; ++i) {
            rig.update(dt, sideways(CharacterRig::kRollSpeed, dt));
        }
        CHECK_THAT(rig.joints().roll, within(CharacterRig::kMaxRoll, 1e-3));
        CHECK_THAT(rig.joints().headRoll, within(0.0, 2e-3)); // the head has caught up
        const Matrices m = rig.pose(kOrigin);
        CHECK(pivot(m, Part::Head).x > 0.05F); // moving toward +x, leaning toward +x
    }
    SECTION("the other way is the mirror") {
        for (int i = 0; i < 120; ++i) {
            rig.update(dt, sideways(-CharacterRig::kRollSpeed, dt));
        }
        CHECK_THAT(rig.joints().roll, within(-CharacterRig::kMaxRoll, 1e-3));
        CHECK(pivot(rig.pose(kOrigin), Part::Head).x < -0.05F);
    }
    SECTION("the lean is capped: three times the speed leans no further") {
        for (int i = 0; i < 120; ++i) {
            rig.update(dt, sideways(3.0F * CharacterRig::kRollSpeed, dt));
            CHECK(rig.joints().roll <= CharacterRig::kMaxRoll + 1e-5F);
        }
        CHECK_THAT(rig.joints().roll, within(CharacterRig::kMaxRoll, 1e-3));
    }
    SECTION("it eases in: no snap on the step the lane change starts") {
        rig.update(dt, sideways(20.0F, dt)); // the first step of a lane change, 20 m/s sideways
        CHECK(rig.joints().roll > 0.0F);
        CHECK(rig.joints().roll < 0.05F * CharacterRig::kMaxRoll);
    }
    SECTION("the head trails the chest in, and trails it out") {
        STATIC_CHECK(CharacterRig::kHeadRate < CharacterRig::kRollRate);
        for (int i = 0; i < 6; ++i) {
            rig.update(dt, sideways(CharacterRig::kRollSpeed, dt));
        }
        // Going in: the chest leans, the head has not yet, so against the chest it tips back.
        CHECK(rig.joints().roll > 0.0F);
        CHECK(rig.joints().headRoll < 0.0F);
        CHECK(rig.joints().roll + rig.joints().headRoll > 0.0F); // but it does lean a little
        for (int i = 0; i < 120; ++i) {
            rig.update(dt, sideways(CharacterRig::kRollSpeed, dt));
        }
        for (int i = 0; i < 12; ++i) {
            rig.update(dt, sideways(0.0F, dt));
        }
        // Coming out: the chest is nearly upright, the head still leaning.
        CHECK(rig.joints().headRoll > 0.0F);
    }
    SECTION("a lane change as the player makes it: in, and settled, with nothing past upright") {
        // The player eases into a lane 2 m away at 10 per second: 20 m/s at first, then less.
        float peak = 0.0F;
        for (int i = 0; i < 180; ++i) {
            const float t = static_cast<float>(i) * dt;
            rig.update(dt, sideways(20.0F * std::exp(-10.0F * t), dt));
            const CharacterPose joints = rig.joints();
            peak = std::max(peak, joints.roll);
            CHECK(joints.roll > -1e-6F);                   // never past upright
            CHECK(joints.roll + joints.headRoll > -1e-6F); // nor the head
        }
        CHECK(peak > 0.6F * CharacterRig::kMaxRoll);
        CHECK(peak <= CharacterRig::kMaxRoll);
        CHECK_THAT(rig.joints().roll, within(0.0, 2e-3)); // a second and a half on
        CHECK_THAT(rig.joints().headRoll, within(0.0, 2e-3));
    }
    SECTION("the lean lies on every pose: standing and in the air too") {
        CharacterRig standing = makeRig();
        for (int i = 0; i < 60; ++i) {
            standing.update(dt, {.lateralSpeed = CharacterRig::kRollSpeed});
        }
        CHECK(standing.runWeight() == 0.0F);
        CHECK(standing.joints().roll > 0.9F * CharacterRig::kMaxRoll);
        for (int i = 0; i < 60; ++i) {
            rig.update(dt, {.distance = 0.05F,
                            .lateralSpeed = CharacterRig::kRollSpeed,
                            .rise = 0.0F,
                            .state = PlayerState::Airborne});
        }
        CHECK(rig.joints().roll > 0.9F * CharacterRig::kMaxRoll);
    }
    SECTION("the same lean at 30, 60, 120 and 144 frames a second") {
        const auto leaned = [&](float hz, float seconds) {
            CharacterRig r = makeRig();
            const float step = 1.0F / hz;
            const int push = static_cast<int>(std::lround(hz / 6.0F)); // a sixth of a second
            const int total = static_cast<int>(std::lround(seconds * hz));
            for (int i = 0; i < total; ++i) {
                r.update(step, {.lateralSpeed = i < push ? CharacterRig::kRollSpeed : 0.0F});
            }
            return std::pair{r.joints().roll, r.joints().headRoll};
        };
        for (const float seconds : {1.0F / 6.0F, 1.0F / 3.0F, 0.5F}) {
            const auto [roll30, head30] = leaned(30.0F, seconds);
            for (const float hz : {60.0F, 120.0F, 144.0F}) {
                INFO(hz << " Hz, " << seconds << " s");
                const auto [roll, head] = leaned(hz, seconds);
                // The chest's spring is exact at any step. The head chases the chest, a target
                // that moves within the step, so it agrees closely and not to the last digit.
                CHECK_THAT(roll, within(roll30, 1e-5));
                CHECK_THAT(head, within(head30, 0.012));
            }
        }
    }
}

// ------------------------------------------------------------------ the fall (M4.15e)
namespace {

constexpr float kImpactTime = CharacterRig::kImpactTime;
constexpr float kRecoilTime = CharacterRig::kRecoilTime;
constexpr float kSeatTime = CharacterRig::kSeatTime;
constexpr float kSlumpTime = CharacterRig::kSlumpTime;
constexpr CharacterMotion kCrashed{.crashed = true};

// Steps a rig through `seconds` of a crash on the ground, `hz` steps a second.
void fall(CharacterRig& rig, float seconds, float hz = 1000.0F) {
    const int steps = static_cast<int>(std::lround(seconds * hz));
    for (int i = 0; i < steps; ++i) {
        rig.update(1.0F / hz, kCrashed);
    }
}

// A runner that hit something `cycles` into its stride, `seconds` ago.
CharacterRig fallenAt(float seconds, float cycles = 0.3F, float hz = 1000.0F) {
    CharacterRig rig = runningAt(cycles);
    fall(rig, seconds, hz);
    return rig;
}

// The hips above the floor, m, for a rig whose feet point is on it.
float hipHeight(const CharacterPose& joints) {
    return CharacterRig::kRootHeight + joints.lift;
}

// What the rig says a seated pelvis needs under its hip joints, m, at this lean.
float seatHeight(float lean) {
    return (CharacterRig::kSeatDepth * std::cos(lean)) +
           (CharacterRig::kSeatBack * std::sin(std::fabs(lean)));
}

// The runner's real meshes, as the vertices of each part: where the body is, not only the
// joints.
struct Body {
    std::array<std::vector<math::Vec3>, CharacterRig::kPartCount> parts;

    // The lowest point of one posed part, world y.
    [[nodiscard]] float lowestOf(const Matrices& m, Part p) const {
        float low = 1.0e9F;
        for (const math::Vec3& v : parts.at(static_cast<std::size_t>(p))) {
            low = std::min(low, math::transformPoint(part(m, p), v).y);
        }
        return low;
    }
    [[nodiscard]] float lowest(const Matrices& m) const {
        float low = 1.0e9F;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            low = std::min(low, lowestOf(m, static_cast<Part>(i)));
        }
        return low;
    }
    // The point of the posed runner furthest ahead, world z: the smallest, the run goes to -z.
    [[nodiscard]] float foremost(const Matrices& m) const {
        float front = 1.0e9F;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            for (const math::Vec3& v : parts.at(i)) {
                front = std::min(front, math::transformPoint(m.at(i), v).z);
            }
        }
        return front;
    }
};

// The shipped kit's runner and its body. Read once: nine OBJ files.
struct RealRunner {
    CharacterRig rig;
    Body body;
};
const RealRunner& realRunner() {
    static const RealRunner runner = [] {
        const fs::path root = platform::fs::assetRoot();
        Kit kit;
        if (!kit.load(root / "kit.txt")) {
            std::abort();
        }
        const std::optional<CharacterRig> rig = CharacterRig::create(kit);
        if (!rig) {
            std::abort();
        }
        Body body;
        for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
            const std::optional<engine::MeshData> mesh =
                engine::loadObj(root / kit.assets()[rig->meshes().at(i)].file);
            if (!mesh) {
                std::abort();
            }
            for (const engine::Vertex& v : mesh->vertices) {
                body.parts.at(i).push_back(v.position);
            }
        }
        return RealRunner{.rig = *rig, .body = std::move(body)};
    }();
    return runner;
}

// A real runner in its stride, `cycles` in, about to be told it crashed.
CharacterRig realRunningAt(float cycles) {
    CharacterRig rig = realRunner().rig;
    rig.update(1.0F, {.distance = 1.0e-6F});
    rig.update(0.0F, {.distance = CharacterRig::kStrideLength * cycles});
    return rig;
}

} // namespace

TEST_CASE("A crash starts the fall's clock, and nothing else does", "[game][character]") {
    SECTION("no clock while the run goes on, on the ground or in the air") {
        CharacterRig rig = runningAt(0.4F);
        CHECK(rig.fallTime() == 0.0F);
        rig.update(0.3F, {.distance = 2.0F, .rise = 0.5F, .state = PlayerState::Airborne});
        CHECK(rig.fallTime() == 0.0F);
        CHECK(rig.breathPhase() == 0.0F);
        CHECK(rig.joints().shift == 0.0F);
    }
    SECTION("the hit keeps the pose it finds: the fall starts from where the body was") {
        // To a thousandth of a radian: the legs are solved again from where their feet were.
        const auto same = [](const CharacterRig& rig, const std::array<float, kPoseFields>& want) {
            const std::array<float, kPoseFields> got = fieldsOf(rig.joints());
            for (std::size_t i = 0; i < kPoseFields; ++i) {
                INFO("field " << i);
                CHECK_THAT(got.at(i), within(want.at(i), 1e-3));
            }
        };
        for (const float cycles : {0.0F, 0.2F, 0.55F, 0.9F}) {
            INFO("hit " << cycles << " of a cycle into the stride");
            CharacterRig rig = runningAt(cycles);
            const std::array<float, kPoseFields> before = fieldsOf(rig.joints());
            rig.update(0.0F, kCrashed);
            same(rig, before);
        }
        // From a jump too: the tuck is what the fall starts with.
        CharacterRig rig = runningRig();
        rig.update(0.2F, {.distance = 1.0F, .rise = 0.1F, .state = PlayerState::Airborne});
        const std::array<float, kPoseFields> before = fieldsOf(rig.joints());
        rig.update(0.0F, {.state = PlayerState::Airborne, .crashed = true});
        same(rig, before);
        // And from standing, with both legs straight: the solver's hardest case.
        CharacterRig standing = makeRig();
        standing.update(0.0F, kCrashed);
        same(standing, std::array<float, kPoseFields>{});
    }
    SECTION("time runs the clock; the distance does nothing any more") {
        CharacterRig rig = runningAt(0.3F);
        const float phase = rig.phase();
        rig.update(0.05F, kCrashed);
        CHECK_THAT(rig.fallTime(), within(0.05F));
        rig.update(0.25F, {.distance = 3.0F, .crashed = true});
        CHECK_THAT(rig.fallTime(), within(0.3F));
        CHECK(rig.phase() == phase); // the stride is over
        // Two rigs, one of them still told it covers ground: the same fall.
        CharacterRig still = fallenAt(0.3F);
        CharacterRig moving = runningAt(0.3F);
        for (int i = 0; i < 300; ++i) {
            moving.update(1.0e-3F, {.distance = 0.01F, .lateralSpeed = 0.0F, .crashed = true});
        }
        const std::array<float, kPoseFields> a = fieldsOf(still.joints());
        const std::array<float, kPoseFields> b = fieldsOf(moving.joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(a.at(i), within(b.at(i), 1e-4));
        }
    }
    SECTION("a crash in the air waits in the recoil until the feet point is down") {
        CharacterRig rig = runningRig();
        rig.update(0.2F, {.distance = 1.0F, .rise = 0.1F, .state = PlayerState::Airborne});
        const CharacterMotion falling{.state = PlayerState::Airborne, .crashed = true};
        for (int i = 0; i < 100; ++i) {
            rig.update(0.01F, falling);
        }
        CHECK(rig.fallTime() == kRecoilTime);
        CHECK(rig.breathPhase() == 0.0F);
        // Still up on its legs' length, far from seated.
        CHECK(hipHeight(rig.joints()) > 0.5F);
        // It lands, and the rest of the fall plays from there.
        rig.update(0.1F, kCrashed);
        CHECK_THAT(rig.fallTime(), within(kRecoilTime + 0.1F));
        fall(rig, 1.0F);
        CHECK_THAT(rig.joints().shift, within(CharacterRig::kFallShift));
    }
    SECTION("a short hop of a crash: under the recoil the clock is not held back") {
        CharacterRig rig = runningRig();
        const CharacterMotion falling{.state = PlayerState::Airborne, .crashed = true};
        rig.update(0.05F, falling);
        CHECK_THAT(rig.fallTime(), within(0.05F));
    }
    SECTION("the flag taken back: the clocks are cleared and the run's pose returns") {
        CharacterRig rig = runningAt(0.3F);
        const std::array<float, kPoseFields> running = fieldsOf(rig.joints());
        fall(rig, 2.0F);
        REQUIRE(rig.breathPhase() > 0.0F);
        rig.update(0.0F, {});
        CHECK(rig.fallTime() == 0.0F);
        CHECK(rig.breathPhase() == 0.0F);
        // No time passed and no ground was covered: the run weight and the phase are as they
        // were.
        CHECK(fieldsOf(rig.joints()) == running);
    }
}

TEST_CASE("The fall in beats: the impact, the recoil, the seat and the slump",
          "[game][character]") {
    const CharacterRig run = runningAt(0.3F);
    const CharacterPose running = run.joints();

    SECTION("the impact: the hips stop where they are, the chest and the head go on") {
        const CharacterPose j = fallenAt(kImpactTime).joints();
        CHECK_THAT(j.shift, within(0.0F, 1e-3));
        CHECK_THAT(hipHeight(j), within(CharacterRig::kImpactHips, 2e-3));
        CHECK(j.chest > math::radians(10.0F)); // the chest still forward over stopped hips
        CHECK(j.pelvis < running.pelvis);      // which have straightened under it
        CHECK(j.head > math::radians(10.0F));  // the head thrown down and forward
        CHECK(j.head > running.head + math::radians(20.0F));
        // The forearms come up in front of the face: the elbows shut, on both sides alike.
        CHECK(j.left.elbow < math::radians(-90.0F));
        CHECK_THAT(j.left.elbow, within(j.right.elbow, 1e-3));
        CHECK_THAT(j.left.upperArm, within(j.right.upperArm, 1e-3));
    }
    SECTION("the impact is sudden: half of it is done in under a third of its time") {
        const CharacterPose third = fallenAt(kImpactTime * 0.3F, 0.3F, 10000.0F).joints();
        const CharacterPose full = fallenAt(kImpactTime, 0.3F, 10000.0F).joints();
        const float done = (third.head - running.head) / (full.head - running.head);
        CHECK(done > 0.5F);
        CHECK(done < 0.52F); // 1 - 0.7^2: fast at first, then held
    }
    SECTION("the recoil: thrown back, the spine arched, the arms flung up") {
        const CharacterRig rig = fallenAt(kRecoilTime);
        const CharacterPose j = rig.joints();
        CHECK(j.pelvis < math::radians(-15.0F));
        CHECK(j.chest < 0.0F);
        CHECK(j.head < 0.0F); // the head back
        CHECK(j.shift > 0.1F);
        CHECK(hipHeight(j) < CharacterRig::kImpactHips - 0.03F);
        CHECK(hipHeight(j) > 0.5F); // and still a long way to fall
        const Matrices m = rig.pose(kOrigin);
        for (const Part hand : {Part::HandLeft, Part::HandRight}) {
            CHECK(pivot(m, hand).y > pivot(m, Part::Head).y); // above the neck
        }
        // One foot has come off the floor.
        CHECK_THAT(pivot(m, Part::FootLeft).y, within(kSole, 1e-3));
        CHECK(pivot(m, Part::FootRight).y > kSole + 0.1F);
    }
    SECTION("the seat: the hips on the floor behind the feet, the knees up, the hands back") {
        const CharacterRig rig = fallenAt(kSeatTime);
        const CharacterPose j = rig.joints();
        CHECK_THAT(j.shift, within(CharacterRig::kFallShift, 1e-3));
        CHECK_THAT(hipHeight(j), within(seatHeight(j.pelvis), 2e-3));
        CHECK(j.pelvis + j.chest < math::radians(-30.0F)); // rocked back
        const Matrices m = rig.pose(kOrigin);
        for (const Part foot : {Part::FootLeft, Part::FootRight}) {
            // Both ankles dragged back by kFallFeet, soles level on the floor.
            CHECK_THAT(pivot(m, foot).z, within(CharacterRig::kFallFeet, 2e-3));
            CHECK_THAT(pivot(m, foot).y, within(kSole, 2e-3));
            CHECK_THAT(pointOf(m, foot, math::Vec3(0.0F, -kSole, kToe)).y, within(0.0F, 2e-3));
        }
        for (const Part shin : {Part::ShinLeft, Part::ShinRight}) {
            CHECK(pivot(m, shin).y > pivot(m, Part::Pelvis).y + 0.1F); // the knees up
        }
        for (const Part hand : {Part::HandLeft, Part::HandRight}) {
            CHECK(pivot(m, hand).z > pivot(m, Part::Pelvis).z + 0.2F); // behind the hips
            CHECK(pivot(m, hand).y < 0.15F);                           // and down
        }
    }
    SECTION("the slump: the chest over the knees, the head hanging, the arms forward") {
        CharacterRig rig = fallenAt(kSlumpTime);
        const CharacterPose j = rig.joints();
        CHECK(j.pelvis + j.chest > math::radians(15.0F));
        CHECK(j.head > math::radians(20.0F));
        CHECK_THAT(j.shift, within(CharacterRig::kFallShift));
        const Matrices m = rig.pose(kOrigin);
        for (const Part hand : {Part::HandLeft, Part::HandRight}) {
            CHECK(pivot(m, hand).z < pivot(m, Part::Pelvis).z - 0.1F); // ahead of the hips
        }
        // The feet have not moved since the seat.
        const Matrices seat = fallenAt(kSeatTime).pose(kOrigin);
        checkVec(pivot(m, Part::FootLeft), pivot(seat, Part::FootLeft), 2e-3);
        checkVec(pivot(m, Part::FootRight), pivot(seat, Part::FootRight), 2e-3);
    }
    SECTION("the runner falls back, never forward, and stays facing the way it ran") {
        float last = 0.0F;
        CharacterRig rig = runningAt(0.3F);
        for (int i = 0; i < 1500; ++i) {
            rig.update(1.0e-3F, kCrashed);
            const CharacterPose j = rig.joints();
            CHECK(j.shift >= last);
            last = j.shift;
            if (rig.fallTime() >= kImpactTime) {
                CHECK(j.twist == 0.0F); // the stride's twist is gone with the stride
            }
        }
    }
    SECTION("the fall is the same whatever the stride was, once the impact is over") {
        const std::array<float, kPoseFields> a = fieldsOf(fallenAt(0.3F, 0.1F).joints());
        const std::array<float, kPoseFields> b = fieldsOf(fallenAt(0.3F, 0.65F).joints());
        for (std::size_t i = 0; i < kPoseFields; ++i) {
            INFO("field " << i);
            CHECK_THAT(a.at(i), within(b.at(i), 1e-5));
        }
    }
}

TEST_CASE("The hips fall like a thrown thing and stop on the floor", "[game][character]") {
    const float flight = kSeatTime - kImpactTime;
    const auto hipsAt = [&](float share) {
        return fallenAt(kImpactTime + (flight * share), 0.3F, 10000.0F).joints();
    };

    SECTION("back at a steady speed: equal times, equal distances") {
        for (const float share : {0.25F, 0.5F, 0.75F}) {
            INFO("share " << share);
            CHECK_THAT(hipsAt(share).shift, within(CharacterRig::kFallShift * share, 2e-3));
        }
    }
    SECTION("down faster and faster: a quarter of the drop in the first half of the time") {
        const float drop = CharacterRig::kImpactHips - hipHeight(hipsAt(1.0F));
        REQUIRE(drop > 0.5F);
        for (const float share : {0.25F, 0.5F, 0.75F}) {
            INFO("share " << share);
            CHECK_THAT(CharacterRig::kImpactHips - hipHeight(hipsAt(share)),
                       within(drop * share * share, 3e-3));
        }
    }
    SECTION("they meet the floor at full speed: no easing into it") {
        const float drop = CharacterRig::kImpactHips - hipHeight(hipsAt(1.0F));
        const float last = hipHeight(hipsAt(0.98F)) - hipHeight(hipsAt(1.0F));
        // A parabola covers 1 - 0.98^2 of its drop in its last fiftieth; an S-curve next to none.
        CHECK_THAT(last, within(drop * (1.0F - (0.98F * 0.98F)), 2e-3));
    }
    SECTION("then one small rebound that rises and dies away") {
        CharacterRig rig = fallenAt(kSeatTime);
        float peak = 0.0F;
        float peakAt = 0.0F;
        for (int i = 1; i <= 1000; ++i) {
            rig.update(1.0e-3F, kCrashed);
            const CharacterPose j = rig.joints();
            const float above = hipHeight(j) - seatHeight(j.pelvis);
            CHECK(above > -1.0e-5F); // never into the floor
            if (above > peak) {
                peak = above;
                peakAt = static_cast<float>(i) * 1.0e-3F;
            }
        }
        CHECK_THAT(peak, within(CharacterRig::kSeatBounce, 2e-4));
        CHECK_THAT(peakAt, within(1.0F / CharacterRig::kBounceRate, 3e-3));
        const CharacterPose rest = rig.joints();
        CHECK_THAT(hipHeight(rest), within(seatHeight(rest.pelvis), 1e-4)); // died away
    }
    SECTION("seated, the pelvis lies on the floor however it is tipped") {
        const RealRunner& real = realRunner();
        // The rig's two seat constants are the mesh's own: its underside and its rear edge.
        float under = 0.0F;
        float rear = 0.0F;
        for (const math::Vec3& v : real.body.parts.at(static_cast<std::size_t>(Part::Pelvis))) {
            under = std::min(under, v.y);
            rear = std::min(rear, v.z); // the meshes face +z
        }
        CHECK_THAT(-under, within(CharacterRig::kSeatDepth, 1e-3));
        CHECK_THAT(-rear, within(CharacterRig::kSeatBack, 1e-3));
        for (const float seconds : {kSeatTime, 0.6F, kSlumpTime, 4.0F}) {
            INFO("seconds " << seconds);
            CharacterRig rig = realRunningAt(0.3F);
            fall(rig, seconds);
            const float bounce =
                hipHeight(rig.joints()) - seatHeight(rig.joints().pelvis); // not yet died away
            // The mesh is bevelled, so a tipped pelvis rests a little above its sharp edge.
            const float rest = real.body.lowestOf(rig.pose(kOrigin), Part::Pelvis) - bounce;
            CHECK(rest > -1.0e-4F);
            CHECK(rest < 0.012F);
        }
    }
}

TEST_CASE("As the seat lands the hands are on the floor behind it", "[game][character]") {
    const RealRunner& real = realRunner();
    CharacterRig rig = realRunningAt(0.3F);
    fall(rig, kSeatTime);
    const Matrices m = rig.pose(kOrigin);
    for (const Part hand : {Part::HandLeft, Part::HandRight}) {
        CHECK_THAT(real.body.lowestOf(m, hand), within(0.0F, 0.01));
        CHECK(real.body.lowestOf(m, hand) > -1.0e-3F);
    }
    // Then they come off it: in the slump nothing above the seat touches the floor.
    fall(rig, kSlumpTime - kSeatTime);
    const Matrices slumped = rig.pose(kOrigin);
    for (const Part hand : {Part::HandLeft, Part::HandRight}) {
        CHECK(real.body.lowestOf(slumped, hand) > 0.02F);
    }
}

namespace {

// One crash on the ground, followed for three seconds against the real meshes.
void wholeFall(const RealRunner& real, float cycles) {
    INFO("hit " << cycles << " of a cycle into the stride");
    CharacterRig rig = realRunningAt(cycles);
    const float reachAtHit = real.body.foremost(rig.pose(kOrigin));
    for (int i = 1; i <= 720; ++i) {
        rig.update(1.0F / 240.0F, kCrashed);
        const float t = rig.fallTime();
        const Matrices m = rig.pose(kOrigin);
        INFO("t = " << t);
        // The floor: nothing goes under it, from the hit on. A millimetre for the floats.
        CHECK(real.body.lowest(m) > -1.0e-3F);
        // What is ahead. The fall reaches no further than the run did at the hit or than the
        // braced forearms do, half a metre, give or take the arc an arm swings on. It is well
        // behind that by the recoil, and seated the whole body is behind the feet point.
        const float front = real.body.foremost(m);
        CHECK(front > std::min(reachAtHit, -0.5F) - 0.02F);
        if (t >= kRecoilTime) {
            CHECK(front > -0.2F);
        }
        if (t >= kSeatTime) {
            CHECK(front > 0.0F);
        }
        // The left foot is never lifted: its sole is on the floor from the impact on.
        if (t >= kImpactTime) {
            CHECK_THAT(real.body.lowestOf(m, Part::FootLeft), within(0.0F, 1e-3));
        }
    }
}

} // namespace

TEST_CASE("Through the whole fall the body stays out of the floor and out of the obstacle",
          "[game][character]") {
    const RealRunner& real = realRunner();
    SECTION("a crash on the ground, at six points of the stride") {
        for (const float cycles : {0.0F, 0.13F, 0.3F, 0.5F, 0.63F, 0.8F}) {
            wholeFall(real, cycles);
        }
    }
    SECTION("a crash in the air: the same against the feet point as it comes down") {
        CharacterRig rig = realRunner().rig;
        rig.update(1.0F, {.distance = 1.0e-6F});
        rig.update(0.2F, {.distance = 1.0F, .rise = -0.2F, .state = PlayerState::Airborne});
        for (int i = 1; i <= 480; ++i) {
            // 0.25 s still in the air, then down.
            rig.update(1.0F / 240.0F,
                       {.state = i <= 60 ? PlayerState::Airborne : PlayerState::Grounded,
                        .crashed = true});
            INFO("step " << i);
            CHECK(real.body.lowest(rig.pose(kOrigin)) > -0.03F);
        }
        CHECK_THAT(rig.joints().shift, within(CharacterRig::kFallShift));
    }
}

TEST_CASE("The fall is continuous and does not depend on the frame rate", "[game][character]") {
    SECTION("no joint jumps: not at the hit, not between two beats, not as the seat lands") {
        for (const float cycles : {0.0F, 0.3F, 0.7F}) {
            CharacterRig rig = runningAt(cycles);
            std::array<float, kPoseFields> last = fieldsOf(rig.joints());
            for (int i = 0; i < 6000; ++i) {
                rig.update(1.0e-3F, kCrashed);
                const std::array<float, kPoseFields> now = fieldsOf(rig.joints());
                for (std::size_t f = 0; f < kPoseFields; ++f) {
                    INFO("field " << f << " at step " << i << ", hit at " << cycles);
                    // The first two fields are metres: the hips land at 3 m/s. The rest are
                    // radians, and the fastest is an arm on its way down to the seat: 30 a
                    // second for a moment. In the impact a leg that was straight buckles, and
                    // there a bend grows like a square root: steep for a moment, never a jump.
                    const bool buckling = rig.fallTime() < kImpactTime + 1.0e-3F;
                    const float angle = buckling ? 0.4F : 0.045F;
                    const float most = f < 2 ? 0.004F : angle;
                    CHECK(std::isfinite(now.at(f)));
                    CHECK(std::fabs(now.at(f) - last.at(f)) < most);
                }
                last = now;
            }
        }
    }
    SECTION("the hit itself is no jump: the shorter the first step, the smaller the change") {
        for (const float cycles : {0.0F, 0.17F, 0.3F, 0.5F, 0.7F}) {
            float before = 1.0e9F;
            for (const float dt : {1.0e-3F, 1.0e-5F, 1.0e-7F}) {
                CharacterRig rig = runningAt(cycles);
                const std::array<float, kPoseFields> hit = fieldsOf(rig.joints());
                rig.update(dt, kCrashed);
                const std::array<float, kPoseFields> now = fieldsOf(rig.joints());
                float change = 0.0F;
                for (std::size_t f = 0; f < kPoseFields; ++f) {
                    change = std::max(change, std::fabs(now.at(f) - hit.at(f)));
                }
                INFO("hit at " << cycles << ", first step " << dt << " s");
                CHECK(change < before);
                before = change;
            }
            CHECK(before < 0.01F);
        }
    }
    SECTION("the same fall at 30, 60, 144 and 1000 steps a second") {
        for (const float seconds : {0.1F, 0.3F, 0.5F, 1.0F, 3.0F, 9.0F}) {
            for (const float hz : {30.0F, 60.0F, 144.0F}) {
                // Whole steps only: the nearest count, and the fine rig stepped to that time.
                const int steps = static_cast<int>(std::lround(seconds * hz));
                const float reached = static_cast<float>(steps) / hz;
                CharacterRig coarse = runningAt(0.3F);
                for (int i = 0; i < steps; ++i) {
                    coarse.update(1.0F / hz, kCrashed);
                }
                CharacterRig match = fallenAt(0.0F);
                const int fineSteps = static_cast<int>(std::lround(reached * 10000.0F));
                for (int i = 0; i < fineSteps; ++i) {
                    match.update(1.0e-4F, kCrashed);
                }
                const std::array<float, kPoseFields> a = fieldsOf(coarse.joints());
                const std::array<float, kPoseFields> b = fieldsOf(match.joints());
                for (std::size_t f = 0; f < kPoseFields; ++f) {
                    INFO("field " << f << " after " << seconds << " s at " << hz << " Hz");
                    CHECK_THAT(a.at(f), within(b.at(f), 2e-3));
                }
                CHECK_THAT(std::remainder(coarse.breathPhase() - match.breathPhase(), kTau),
                           within(0.0F, 5e-3));
            }
        }
    }
}

TEST_CASE("Seated, the runner goes on breathing", "[game][character]") {
    SECTION("the breath waits for the seat") {
        CharacterRig rig = runningAt(0.3F);
        fall(rig, kSeatTime - 0.005F);
        CHECK(rig.breathPhase() == 0.0F);
        fall(rig, 0.105F);
        // A tenth of a second in, at the panting rate.
        CHECK_THAT(rig.breathPhase(), within(CharacterRig::kPantRate * 0.1F, 0.02));
    }
    SECTION("a step that straddles the seat breathes only for its part after it") {
        CharacterRig rig = runningAt(0.3F);
        rig.update(kSeatTime - 0.1F, kCrashed);
        rig.update(0.15F, kCrashed); // 0.05 s of it seated
        CHECK_THAT(rig.breathPhase(), within(CharacterRig::kPantRate * 0.05F, 0.01));
    }
    SECTION("panting first, then calm: the clock slows to the resting rate and stays there") {
        CharacterRig rig = fallenAt(kSeatTime);
        float last = rig.breathPhase();
        float lastRate = 1.0e9F;
        for (int i = 1; i <= 80; ++i) {
            fall(rig, 0.1F);
            const float rate = math::wrapTau(rig.breathPhase() - last) / 0.1F;
            last = rig.breathPhase();
            INFO("at " << 0.1F * static_cast<float>(i) << " s after the seat: " << rate);
            CHECK(rate < lastRate + 1.0e-3F); // never faster again
            CHECK(rate < CharacterRig::kPantRate + 1.0e-3F);
            CHECK(rate > CharacterRig::kBreathRate - 1.0e-3F);
            if (static_cast<float>(i) * 0.1F > CharacterRig::kCalmTime + 0.1F) {
                CHECK_THAT(rate, within(CharacterRig::kBreathRate, 2e-3));
            }
            lastRate = rate;
        }
        CHECK(rig.breathPhase() >= 0.0F);
        CHECK(rig.breathPhase() < kTau);
    }
    SECTION("the clock never jumps while its rate drops, and stays in [0, 2π) for an hour") {
        CharacterRig rig = fallenAt(kSeatTime);
        float last = rig.breathPhase();
        for (int i = 0; i < 6000; ++i) {
            rig.update(1.0e-3F, kCrashed);
            const float step = math::wrapTau(rig.breathPhase() - last);
            CHECK(step < (CharacterRig::kPantRate * 1.0e-3F) + 1.0e-4F);
            CHECK(step > (CharacterRig::kBreathRate * 1.0e-3F) - 1.0e-4F);
            last = rig.breathPhase();
        }
        for (int i = 0; i < 3600 * 30; ++i) {
            rig.update(1.0F / 30.0F, kCrashed);
        }
        CHECK(rig.breathPhase() >= 0.0F);
        CHECK(rig.breathPhase() < kTau);
        CHECK(std::isfinite(rig.joints().chest));
    }

    // Ten seconds after the crash, calm: one whole breath, sampled.
    CharacterRig rig = fallenAt(10.0F);
    const Matrices start = rig.pose(kOrigin);
    const float period = kTau / CharacterRig::kBreathRate;
    float chestLow = 1.0e9F;
    float chestHigh = -1.0e9F;
    float chestHighAt = 0.0F;
    float headHighAt = 0.0F;
    float headHigh = -1.0e9F;
    float heldLow = 1.0e9F; // the chest's turn plus what the upper arm gives back of it
    float heldHigh = -1.0e9F;
    float spreadLow = 1.0e9F;
    float spreadHigh = -1.0e9F;
    const int samples = static_cast<int>(period * 1000.0F);
    for (int i = 0; i < samples; ++i) {
        rig.update(1.0e-3F, kCrashed);
        const CharacterPose j = rig.joints();
        const Matrices m = rig.pose(kOrigin);
        const float t = static_cast<float>(i) * 1.0e-3F;
        chestLow = std::min(chestLow, j.chest);
        if (j.chest > chestHigh) {
            chestHigh = j.chest;
            chestHighAt = t;
        }
        // The head's own joint moves against the chest's: its low is the chest's high.
        if (-j.head > headHigh) {
            headHigh = -j.head;
            headHighAt = t;
        }
        spreadLow = std::min(spreadLow, j.left.armSpread);
        spreadHigh = std::max(spreadHigh, j.left.armSpread);
        const float held = j.chest + (j.left.upperArm / CharacterRig::kBreathArm);
        heldLow = std::min(heldLow, held);
        heldHigh = std::max(heldHigh, held);

        // What sits on the floor does not move at all.
        for (const Part still : {Part::Pelvis, Part::ThighLeft, Part::ShinLeft, Part::FootLeft,
                                 Part::ThighRight, Part::ShinRight, Part::FootRight}) {
            REQUIRE(part(m, still) == part(start, still));
        }
        CHECK(j.left.upperArm == j.right.upperArm); // both sides breathe alike
        CHECK(j.left.armSpread == j.right.armSpread);
    }

    SECTION("the chest still rises and sinks, by kBreathChest each way") {
        CHECK_THAT(chestHigh - chestLow, within(2.0F * CharacterRig::kBreathChest, 2e-4));
    }
    SECTION("the head gives a share of it back, a little late") {
        // Later than the chest by kBreathLag of the clock.
        const float late = headHighAt - chestHighAt;
        const float lag = CharacterRig::kBreathLag / CharacterRig::kBreathRate;
        CHECK_THAT(std::remainder(late - lag, period), within(0.0F, 5e-3));
    }
    SECTION("the arms hang: they give kBreathArm of the chest's turn back, in step with it") {
        CHECK_THAT(heldHigh - heldLow, within(0.0F, 1e-5));
        // And they shrug: out as the chest lifts, in as it sinks.
        CHECK_THAT(spreadHigh - spreadLow,
                   within(2.0F * CharacterRig::kBreathShrug * CharacterRig::kBreathChest, 2e-4));
    }
    SECTION("it shows: the shoulders travel a few centimetres, the head more") {
        CharacterRig probe = fallenAt(10.0F);
        math::Vec3 lowS(1e9F, 1e9F, 1e9F);
        math::Vec3 highS(-1e9F, -1e9F, -1e9F);
        float headLow = 1e9F;
        float headTop = -1e9F;
        for (int i = 0; i < samples; i += 5) {
            fall(probe, 0.005F);
            const Matrices m = probe.pose(kOrigin);
            const math::Vec3 shoulder = pivot(m, Part::UpperArmLeft);
            lowS = math::Vec3(std::min(lowS.x, shoulder.x), std::min(lowS.y, shoulder.y),
                              std::min(lowS.z, shoulder.z));
            highS = math::Vec3(std::max(highS.x, shoulder.x), std::max(highS.y, shoulder.y),
                               std::max(highS.z, shoulder.z));
            const float crown = pointOf(m, Part::Head, math::Vec3(0.0F, 0.4F, 0.0F)).y;
            headLow = std::min(headLow, crown);
            headTop = std::max(headTop, crown);
        }
        CHECK(math::length(highS - lowS) > 0.03F);
        CHECK(math::length(highS - lowS) < 0.08F);
        CHECK(headTop - headLow > 0.01F);
    }
}

TEST_CASE("Right after the fall the runner pants: deeper breaths, and faster",
          "[game][character]") {
    // The first whole breath after the slump against one ten seconds later.
    const auto swing = [](float from, float seconds) {
        CharacterRig rig = fallenAt(from);
        float low = 1.0e9F;
        float high = -1.0e9F;
        for (int i = 0; i < static_cast<int>(seconds * 500.0F); ++i) {
            rig.update(2.0e-3F, kCrashed);
            low = std::min(low, rig.joints().chest);
            high = std::max(high, rig.joints().chest);
        }
        return high - low;
    };
    const float early = swing(kSlumpTime, 1.0F);
    const float late = swing(12.0F, 3.0F);
    CHECK_THAT(late, within(2.0F * CharacterRig::kBreathChest, 5e-4));
    CHECK(early > late * 1.3F);
    CHECK(early < (2.0F * CharacterRig::kPantChest) + 1.0e-4F);
}

TEST_CASE("CharacterRig::reset returns to phase 0, standing and at rest", "[game][character]") {
    CharacterRig rig = runningAt(0.2F);
    rig.update(
        0.05F,
        {.distance = 0.1F, .lateralSpeed = 9.0F, .rise = 0.4F, .state = PlayerState::Airborne});
    REQUIRE(rig.phase() > 0.0F);
    REQUIRE(rig.jumpWeight() > 0.0F);
    REQUIRE(rig.runWeight() == 1.0F);
    REQUIRE(rig.joints().roll != 0.0F);
    // And a crash on top, long enough to be seated and breathing.
    for (int i = 0; i < 240; ++i) {
        rig.update(1.0F / 120.0F, {.crashed = true});
    }
    REQUIRE(rig.fallTime() > CharacterRig::kSlumpTime);
    REQUIRE(rig.breathPhase() > 0.0F);
    REQUIRE(rig.joints().shift > 0.0F);

    rig.reset();
    CHECK(rig.phase() == 0.0F);
    CHECK(rig.jumpWeight() == 0.0F);
    CHECK(rig.runWeight() == 0.0F);
    CHECK(rig.fallTime() == 0.0F);
    CHECK(rig.breathPhase() == 0.0F);
    CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
    CHECK(rig.pose(kOrigin) == makeRig().pose(kOrigin));
    // And nothing is left moving: a step later it still stands, with no dip and no lean.
    rig.update(1.0F / 120.0F, {});
    CHECK(fieldsOf(rig.joints()) == std::array<float, kPoseFields>{});
    // The first step of the next run starts on the ground: no landing dip from the last one.
    rig.update(1.0F / 120.0F, {.distance = 0.1F});
    CHECK(rig.joints().roll == 0.0F);
    CharacterRig fresh = makeRig();
    fresh.update(1.0F / 120.0F, {});
    fresh.update(1.0F / 120.0F, {.distance = 0.1F});
    CHECK(fieldsOf(rig.joints()) == fieldsOf(fresh.joints()));
}

// ------------------------------------------------------------------ per frame cost
TEST_CASE("CharacterRig::update, joints, pose and lerp never allocate", "[game][character]") {
    CharacterRig rig = runningRig();
    const math::Vec3 feet(-2.0F, 0.0F, -12.0F);

    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        rig.update(1.0F / 60.0F,
                   {.distance = 0.15F,
                    .lateralSpeed = i % 50 < 10 ? 12.0F : 0.0F,
                    .rise = 1.0F - (static_cast<float>(i % 90) / 15.0F),
                    .state = i % 90 < 30 ? PlayerState::Airborne : PlayerState::Grounded});
        const CharacterPose joints = rig.joints();
        const Matrices m = rig.pose(feet);
        const Matrices bent = rig.pose(feet, lerp(joints, kRunPose, 0.5F));
        const LegAngles leg = game::solveLeg(kThigh, kShin, 0.1F, 0.6F);
        CHECK(leg.knee > 0.0F);
        CHECK(m.at(0).at(3, 3) == 1.0F);
        CHECK(bent.at(14).at(3, 3) == 1.0F);
    }
    // A crash, the fall and ten seconds of breathing.
    for (int i = 0; i < 600; ++i) {
        rig.update(1.0F / 60.0F, {.crashed = true});
        const Matrices m = rig.pose(feet);
        CHECK(m.at(0).at(3, 3) == 1.0F);
    }
    CHECK(g_allocations == before);
}
