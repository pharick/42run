// M3.3: the character rig - sockets from kit.txt, a distance-driven walk cycle, the jump pose
// blend and the six part matrices. Pure math, no GL.

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/character.hpp"
#include "game/kit.hpp"
#include "game/player.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <optional>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;
using Catch::Matchers::WithinAbs;
using game::CharacterRig;
using game::CharacterSkeleton;
using game::Kit;
using game::PlayerState;
using Part = game::CharacterRig::Part;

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

// The char_torso sockets as assets/kit.txt declares them (tools/json2kit.py from kit.json).
constexpr CharacterSkeleton kSkeleton{
    .neck = math::Vec3(0.0F, 0.64F, 0.0F),
    .shoulderLeft = math::Vec3(-0.31F, 0.52F, 0.0F),
    .shoulderRight = math::Vec3(0.31F, 0.52F, 0.0F),
    .hipLeft = math::Vec3(-0.13F, 0.0F, 0.0F),
    .hipRight = math::Vec3(0.13F, 0.0F, 0.0F),
};
constexpr float kArmLength = 0.64F; // char_arm: pivot at the shoulder, hangs to y = -0.64
constexpr float kLegLength = 0.8F;  // char_leg: pivot at the hip, hangs to y = -0.8

const math::Mat4& part(const std::array<math::Mat4, CharacterRig::kPartCount>& m, Part p) {
    return m.at(static_cast<std::size_t>(p));
}

// Where a part's own origin (its pivot) lands in the world.
math::Vec3 pivot(const std::array<math::Mat4, CharacterRig::kPartCount>& m, Part p) {
    return math::transformPoint(part(m, p), math::Vec3(0.0F, 0.0F, 0.0F));
}

// Where a limb's far end lands: the arm's hand or the leg's foot.
math::Vec3 tip(const std::array<math::Mat4, CharacterRig::kPartCount>& m, Part p, float length) {
    return math::transformPoint(part(m, p), math::Vec3(0.0F, -length, 0.0F));
}

void checkVec(math::Vec3 got, math::Vec3 want) {
    CHECK_THAT(got.x, within(want.x));
    CHECK_THAT(got.y, within(want.y));
    CHECK_THAT(got.z, within(want.z));
}

// Scratch files live in a unique per-process directory under the system temp dir.
class TempDir {
public:
    TempDir() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() / ("42run-test_character-" + std::to_string(stamp));
        fs::create_directories(dir_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    [[nodiscard]] fs::path write(std::string_view name, std::string_view text) const {
        const fs::path path = dir_ / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
        return path;
    }

private:
    fs::path dir_;
};

class CaptureStderr {
public:
    CaptureStderr() : old_(std::cerr.rdbuf(buffer_.rdbuf())) {}
    ~CaptureStderr() { std::cerr.rdbuf(old_); }
    CaptureStderr(const CaptureStderr&) = delete;
    CaptureStderr& operator=(const CaptureStderr&) = delete;
    CaptureStderr(CaptureStderr&&) = delete;
    CaptureStderr& operator=(CaptureStderr&&) = delete;
    [[nodiscard]] std::string str() const { return buffer_.str(); }

private:
    std::ostringstream buffer_;
    std::streambuf* old_;
};

constexpr std::string_view kTorsoLine =
    "asset char_torso models/char_torso.obj 180 -0.25 0 -0.24 0.25 0.64 0.18 none\n";

// The one line fromKit prints when a torso socket is missing.
constexpr std::string_view kSocketsMessage =
    "game: char_torso needs neck, shoulder_l/r and hip_l/r attach lines\n";

// kSkeleton as attach lines, to follow kTorsoLine.
constexpr std::string_view kSocketLines = "attach char_torso neck 0 0.64 0\n"
                                          "attach char_torso shoulder_l -0.31 0.52 0\n"
                                          "attach char_torso shoulder_r 0.31 0.52 0\n"
                                          "attach char_torso hip_l -0.13 0 0\n"
                                          "attach char_torso hip_r 0.13 0 0\n";
// The other three part assets. A filler first, so that no part sits at kit position 0 by luck.
constexpr std::string_view kFillerLine = "asset crate models/crate.obj 12 0 0 0 1 1 1 none\n";
constexpr std::string_view kHeadLine = "asset char_head models/char_head.obj 84 0 0 0 1 1 1 none\n";
constexpr std::string_view kArmLine = "asset char_arm models/char_arm.obj 36 0 0 0 1 1 1 none\n";
constexpr std::string_view kLegLine = "asset char_leg models/char_leg.obj 60 0 0 0 1 1 1 none\n";

// The smallest kit a rig can be built from: positions crate 0, torso 1, head 2, arm 3, leg 4.
std::string rigKitText() {
    std::string text;
    for (const std::string_view line :
         {kFillerLine, kTorsoLine, kSocketLines, kHeadLine, kArmLine, kLegLine}) {
        text += line;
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

} // namespace

// ------------------------------------------------------------------ CharacterRig::create
TEST_CASE("CharacterRig::create resolves the sockets and the six part meshes from the kit",
          "[game][character]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("the part meshes are the kit positions, indexed by Part; arms and legs share one") {
        REQUIRE(kit.load(tmp.write("rig.txt", rigKitText())));
        const std::optional<CharacterRig> rig = CharacterRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const std::array<game::AssetId, CharacterRig::kPartCount>& meshes = rig->meshes();
            CHECK(meshes.at(static_cast<std::size_t>(Part::Torso)) == 1);
            CHECK(meshes.at(static_cast<std::size_t>(Part::Head)) == 2);
            CHECK(meshes.at(static_cast<std::size_t>(Part::ArmLeft)) == 3);
            CHECK(meshes.at(static_cast<std::size_t>(Part::ArmRight)) == 3);
            CHECK(meshes.at(static_cast<std::size_t>(Part::LegLeft)) == 4);
            CHECK(meshes.at(static_cast<std::size_t>(Part::LegRight)) == 4);
            // The sockets came through: the head sits on the neck.
            checkVec(pivot(rig->pose(math::Vec3(0.0F, 0.0F, 0.0F)), Part::Head),
                     math::Vec3(0.0F, CharacterRig::kRootHeight + kSkeleton.neck.y, 0.0F));
        }
    }
    SECTION("a missing socket: nullopt and a reason on stderr") {
        std::string text{kFillerLine};
        text += kTorsoLine; // no attach lines
        text += kHeadLine;
        text += kArmLine;
        text += kLegLine;
        REQUIRE(kit.load(tmp.write("bare.txt", text)));
        CHECK_FALSE(CharacterRig::create(kit).has_value());
        CHECK(capture.str() == kSocketsMessage); // fromKit's line, and nothing added to it
    }
    SECTION("a missing part asset: nullopt and the reason names it") {
        std::string text{kTorsoLine};
        text += kSocketLines;
        text += kHeadLine;
        text += kArmLine; // no char_leg
        REQUIRE(kit.load(tmp.write("legless.txt", text)));
        CHECK_FALSE(CharacterRig::create(kit).has_value());
        // Kit::resolve's line, and nothing added to it.
        CHECK(capture.str() == "game: kit has no asset called 'char_leg' for the character\n");
    }
    SECTION("the real kit builds a rig") {
        REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));
        const std::optional<CharacterRig> rig = CharacterRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const game::KitAsset* torso = kit.find("char_torso");
            REQUIRE(torso != nullptr);
            CHECK(rig->meshes().at(static_cast<std::size_t>(Part::Torso)) ==
                  (torso != nullptr ? torso->index : 0));
        }
    }
}

// ------------------------------------------------------------------ CharacterSkeleton
TEST_CASE("CharacterSkeleton::fromKit reads the five torso sockets", "[game][character][assets]") {
    Kit kit;
    CaptureStderr capture;
    REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));

    const std::optional<CharacterSkeleton> loaded = CharacterSkeleton::fromKit(kit);
    REQUIRE(loaded.has_value());
    const CharacterSkeleton skeleton =
        loaded.value_or(CharacterSkeleton{}); // value_or: tidy cannot see REQUIRE
    CHECK(skeleton.neck == kSkeleton.neck);
    CHECK(skeleton.shoulderLeft == kSkeleton.shoulderLeft);
    CHECK(skeleton.shoulderRight == kSkeleton.shoulderRight);
    CHECK(skeleton.hipLeft == kSkeleton.hipLeft);
    CHECK(skeleton.hipRight == kSkeleton.hipRight);
    CHECK(capture.str().empty()); // silent on success

    // Left is -x in model space; the mirror pairs are exact.
    CHECK(skeleton.shoulderLeft.x == -skeleton.shoulderRight.x);
    CHECK(skeleton.hipLeft.x == -skeleton.hipRight.x);
    CHECK(skeleton.shoulderLeft.x < 0.0F);
}

TEST_CASE("CharacterSkeleton::fromKit says what the torso needs when a socket is missing",
          "[game][character]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("a kit that was never loaded") {
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage);
    }
    SECTION("the torso without any attach lines") {
        REQUIRE(kit.load(tmp.write("plain.txt", kTorsoLine)));
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage);
    }
    SECTION("four of the five sockets") {
        const std::string text = std::string(kTorsoLine) + "attach char_torso neck 0 0.64 0\n" +
                                 "attach char_torso shoulder_l -0.31 0.52 0\n" +
                                 "attach char_torso shoulder_r 0.31 0.52 0\n" +
                                 "attach char_torso hip_l -0.13 0 0\n";
        REQUIRE(kit.load(tmp.write("four.txt", text)));
        CHECK_FALSE(CharacterSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage); // one line, whichever socket it is
    }
    SECTION("all five, on the torso") {
        const std::string text = std::string(kTorsoLine) + "attach char_torso neck 0 0.64 0\n" +
                                 "attach char_torso shoulder_l -0.31 0.52 0\n" +
                                 "attach char_torso shoulder_r 0.31 0.52 0\n" +
                                 "attach char_torso hip_l -0.13 0 0\n" +
                                 "attach char_torso hip_r 0.13 0 0\n";
        REQUIRE(kit.load(tmp.write("five.txt", text)));
        const std::optional<CharacterSkeleton> s = CharacterSkeleton::fromKit(kit);
        REQUIRE(s.has_value());
        CHECK(s.value_or(CharacterSkeleton{}).hipRight == math::Vec3(0.13F, 0.0F, 0.0F));
        CHECK(capture.str().empty()); // silent on success
    }
}

// ------------------------------------------------------------------ the standing pose
TEST_CASE("CharacterRig::pose hangs every part from its socket", "[game][character]") {
    const CharacterRig rig = makeRig();
    REQUIRE(rig.phase() == 0.0F);
    REQUIRE(rig.jumpWeight() == 0.0F);

    const math::Vec3 feet(2.0F, 1.0F, -30.0F); // right lane, on a raised chunk
    const auto m = rig.pose(feet);
    const math::Vec3 hips = feet + math::Vec3(0.0F, CharacterRig::kRootHeight, 0.0F);

    SECTION("the torso stands kRootHeight above the feet and faces -z") {
        checkVec(pivot(m, Part::Torso), hips);
        // The meshes are modelled facing +z; the runner travels toward -z.
        const math::Vec3 forward =
            math::transformDirection(part(m, Part::Torso), math::Vec3(0.0F, 0.0F, 1.0F));
        checkVec(forward, math::Vec3(0.0F, 0.0F, -1.0F));
        const math::Vec3 up =
            math::transformDirection(part(m, Part::Torso), math::Vec3(0.0F, 1.0F, 0.0F));
        checkVec(up, math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("the head sits on the neck socket") {
        checkVec(pivot(m, Part::Head), hips + kSkeleton.neck);
    }
    SECTION("arms hang from the shoulders, legs from the hips; the yaw swaps left and right") {
        // After the 180-degree turn the model's left (-x) is the world's +x.
        checkVec(pivot(m, Part::ArmLeft), hips + math::Vec3(0.31F, 0.52F, 0.0F));
        checkVec(pivot(m, Part::ArmRight), hips + math::Vec3(-0.31F, 0.52F, 0.0F));
        checkVec(pivot(m, Part::LegLeft), hips + math::Vec3(0.13F, 0.0F, 0.0F));
        checkVec(pivot(m, Part::LegRight), hips + math::Vec3(-0.13F, 0.0F, 0.0F));
    }
    SECTION("at phase 0 the limbs hang straight: the feet touch the floor at `feet`.y") {
        checkVec(tip(m, Part::LegLeft, kLegLength), feet + math::Vec3(0.13F, 0.0F, 0.0F));
        checkVec(tip(m, Part::LegRight, kLegLength), feet + math::Vec3(-0.13F, 0.0F, 0.0F));
        CHECK_THAT(tip(m, Part::ArmLeft, kArmLength).y, within(hips.y + 0.52F - 0.64F));
    }
    SECTION("every part is a rigid transform: unit axes stay unit and orthogonal") {
        for (std::size_t i = 0; i < CharacterRig::kPartCount; ++i) {
            const math::Mat4& p = m.at(i);
            const math::Vec3 x = math::transformDirection(p, math::Vec3(1.0F, 0.0F, 0.0F));
            const math::Vec3 y = math::transformDirection(p, math::Vec3(0.0F, 1.0F, 0.0F));
            const math::Vec3 z = math::transformDirection(p, math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(math::dot(x, x), within(1.0));
            CHECK_THAT(math::dot(y, y), within(1.0));
            CHECK_THAT(math::dot(z, z), within(1.0));
            CHECK_THAT(math::dot(x, y), within(0.0));
            CHECK_THAT(math::dot(y, z), within(0.0));
            CHECK(p.at(3, 3) == 1.0F);
        }
    }
}

// ------------------------------------------------------------------ the walk cycle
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
    SECTION("a 60 Hz run at 8 m/s cycles every 0.2 s") {
        // 66 frames = 1.1 s = 8.8 m = 5.5 strides: the fifth wrap is well inside the window and
        // the sixth well outside it, so float rounding at the 2π boundary cannot move the count.
        int wraps = 0;
        float last = rig.phase();
        for (int i = 0; i < 66; ++i) {
            rig.update(kDt, 8.0F * kDt, PlayerState::Grounded);
            if (rig.phase() < last) {
                ++wraps;
            }
            last = rig.phase();
        }
        CHECK(wraps == 5);
        CHECK_THAT(rig.phase(), within(math::kPi, 1e-3)); // half a stride into the sixth
    }
}

TEST_CASE("The limbs swing with the phase: legs opposite each other, arms opposite the legs",
          "[game][character]") {
    CharacterRig rig = makeRig();
    const math::Vec3 feet(0.0F, 0.0F, 0.0F);
    const math::Vec3 hips(0.0F, CharacterRig::kRootHeight, 0.0F);

    rig.update(0.0F, CharacterRig::kStrideLength / 4.0F, PlayerState::Grounded); // phase π/2
    const auto m = rig.pose(feet);

    const float legReach = kLegLength * std::sin(CharacterRig::kLegSwing);
    const float armReach = kArmLength * std::sin(CharacterRig::kArmSwing);
    const float dzLegL = tip(m, Part::LegLeft, kLegLength).z - pivot(m, Part::LegLeft).z;
    const float dzLegR = tip(m, Part::LegRight, kLegLength).z - pivot(m, Part::LegRight).z;
    const float dzArmL = tip(m, Part::ArmLeft, kArmLength).z - pivot(m, Part::ArmLeft).z;
    const float dzArmR = tip(m, Part::ArmRight, kArmLength).z - pivot(m, Part::ArmRight).z;

    SECTION("full amplitude at the quarter cycle, in z only") {
        CHECK_THAT(std::abs(dzLegL), within(legReach));
        CHECK_THAT(std::abs(dzLegR), within(legReach));
        CHECK_THAT(std::abs(dzArmL), within(armReach));
        CHECK_THAT(std::abs(dzArmR), within(armReach));
        CHECK_THAT(tip(m, Part::LegLeft, kLegLength).x, within(0.13)); // no sideways
    }
    SECTION("mirror pairs") {
        CHECK_THAT(dzLegL, within(-dzLegR));
        CHECK_THAT(dzArmL, within(-dzArmR));
        CHECK((dzArmL > 0.0F) != (dzLegL > 0.0F)); // left arm against left leg
    }
    SECTION("the swinging foot lifts off the floor, the body bobs up") {
        const float lift = kLegLength * (1.0F - std::cos(CharacterRig::kLegSwing));
        CHECK_THAT(tip(m, Part::LegLeft, kLegLength).y, within(CharacterRig::kBob + lift));
        CHECK_THAT(pivot(m, Part::Torso).y, within(hips.y + CharacterRig::kBob));
    }
    SECTION("the bob is upward only and vanishes when the legs pass") {
        float lowest = 10.0F;
        float highest = 0.0F;
        CharacterRig sweep = makeRig();
        for (int i = 0; i < 200; ++i) {
            sweep.update(0.0F, CharacterRig::kStrideLength / 100.0F, PlayerState::Grounded);
            const float y = pivot(sweep.pose(feet), Part::Torso).y;
            lowest = std::min(lowest, y);
            highest = std::max(highest, y);
        }
        CHECK_THAT(lowest, within(hips.y, 1e-3));
        CHECK_THAT(highest, within(hips.y + CharacterRig::kBob, 1e-4));
        sweep.reset();
        sweep.update(0.0F, CharacterRig::kStrideLength / 2.0F, PlayerState::Grounded); // π
        CHECK_THAT(pivot(sweep.pose(feet), Part::Torso).y, within(hips.y, 1e-6));
    }
}

// ------------------------------------------------------------------ the jump pose
TEST_CASE("CharacterRig blends into the jump pose in the air and back on the ground",
          "[game][character]") {
    CharacterRig rig = makeRig();
    const math::Vec3 feet(0.0F, 0.0F, 0.0F);
    rig.update(0.0F, CharacterRig::kStrideLength / 4.0F, PlayerState::Grounded); // legs apart
    REQUIRE(rig.jumpWeight() == 0.0F);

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
            rig.update(1.0F / 60.0F, 0.0F, PlayerState::Airborne);
            ++frames;
        }
        CHECK(frames == 4); // ceil(60 / 15)
    }
    SECTION("at weight 1 the limbs hang straight whatever the phase") {
        rig.update(1.0F, 0.0F, PlayerState::Airborne);
        const auto m = rig.pose(feet);
        checkVec(tip(m, Part::LegLeft, kLegLength),
                 pivot(m, Part::LegLeft) - math::Vec3(0.0F, kLegLength, 0.0F));
        checkVec(tip(m, Part::ArmRight, kArmLength),
                 pivot(m, Part::ArmRight) - math::Vec3(0.0F, kArmLength, 0.0F));
    }
    SECTION("half way the swing is half the run amplitude") {
        const float full = tip(rig.pose(feet), Part::LegLeft, kLegLength).z;
        rig.update(0.5F / CharacterRig::kPoseBlend, 0.0F, PlayerState::Airborne);
        const auto m = rig.pose(feet);
        const float half = tip(m, Part::LegLeft, kLegLength).z;
        const float pivotZ = pivot(m, Part::LegLeft).z;
        // rotateX(θ/2) is not half the z reach, so compare the angles instead.
        const float angleFull = std::asin(std::abs(full - pivotZ) / kLegLength);
        const float angleHalf = std::asin(std::abs(half - pivotZ) / kLegLength);
        CHECK_THAT(angleHalf, within(angleFull / 2.0F, 1e-4));
    }
    SECTION("the feet stay at `feet` while airborne: the jump height comes from the player") {
        rig.update(1.0F, 0.0F, PlayerState::Airborne);
        const math::Vec3 up(0.0F, 0.7F, -40.0F);
        checkVec(pivot(rig.pose(up), Part::Torso),
                 up + math::Vec3(0.0F, CharacterRig::kRootHeight + CharacterRig::kBob, 0.0F));
    }
}

TEST_CASE("CharacterRig::reset returns to phase 0 and the run pose", "[game][character]") {
    CharacterRig rig = makeRig();
    rig.update(0.1F, 0.7F, PlayerState::Grounded);
    rig.update(1.0F, 0.0F, PlayerState::Airborne);
    REQUIRE(rig.phase() > 0.0F);
    REQUIRE(rig.jumpWeight() == 1.0F);

    rig.reset();
    CHECK(rig.phase() == 0.0F);
    CHECK(rig.jumpWeight() == 0.0F);
    CHECK(rig.pose(math::Vec3(0.0F, 0.0F, 0.0F)) == makeRig().pose(math::Vec3(0.0F, 0.0F, 0.0F)));
}

// ------------------------------------------------------------------ per frame cost
TEST_CASE("CharacterRig::update and pose never allocate", "[game][character]") {
    CharacterRig rig = makeRig();
    const math::Vec3 feet(-2.0F, 0.0F, -12.0F);

    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        rig.update(1.0F / 60.0F, 0.15F,
                   i % 90 < 30 ? PlayerState::Airborne : PlayerState::Grounded);
        const auto m = rig.pose(feet);
        CHECK(m.at(0).at(3, 3) == 1.0F);
    }
    CHECK(g_allocations == before);
}
