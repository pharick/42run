// M3.4: the cat companion - sockets from kit.txt, the lagging lane follow, the distance-driven
// bob, the tail clock and the three part matrices. Pure math, no GL.

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "game/companion.hpp"
#include "game/kit.hpp"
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
using game::CatSkeleton;
using game::CompanionRig;
using game::Kit;
using Part = game::CompanionRig::Part;

namespace {

constexpr double kEps = 1e-5;
constexpr float kTau = 2.0F * math::kPi;
constexpr float kDt = 1.0F / 60.0F;

// WithinAbs takes doubles; these spell the float -> double promotion out (-Wdouble-promotion).
Catch::Matchers::WithinAbsMatcher within(double want, double eps = kEps) {
    return WithinAbs(want, eps);
}
Catch::Matchers::WithinAbsMatcher within(float want, double eps = kEps) {
    return WithinAbs(static_cast<double>(want), eps);
}

// The cat_body sockets as assets/kit.txt declares them (tools/json2kit.py from kit.json).
constexpr CatSkeleton kSkeleton{
    .neck = math::Vec3(0.0F, 0.32F, 0.2F),
    .tail = math::Vec3(0.0F, 0.3F, -0.26F),
};
constexpr float kTailLength = 0.26F; // cat_tail: pivot at the base, rises to y = 0.26

const math::Mat4& part(const std::array<math::Mat4, CompanionRig::kPartCount>& m, Part p) {
    return m.at(static_cast<std::size_t>(p));
}

// Where a part's own origin (its pivot) lands in the world.
math::Vec3 pivot(const std::array<math::Mat4, CompanionRig::kPartCount>& m, Part p) {
    return math::transformPoint(part(m, p), math::Vec3(0.0F, 0.0F, 0.0F));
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
        dir_ = fs::temp_directory_path() / ("42run-test_companion-" + std::to_string(stamp));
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

constexpr std::string_view kBodyLine =
    "asset cat_body models/cat_body.obj 72 -0.11 0 -0.26 0.11 0.34 0.21 none\n";

// The one line fromKit prints when a body socket is missing.
constexpr std::string_view kSocketsMessage = "game: cat_body needs neck and tail attach lines\n";

// kSkeleton as attach lines, to follow kBodyLine.
constexpr std::string_view kSocketLines = "attach cat_body neck 0 0.32 0.2\n"
                                          "attach cat_body tail 0 0.3 -0.26\n";
// The other two part assets. A filler first, so that no part sits at kit position 0 by luck.
constexpr std::string_view kFillerLine = "asset crate models/crate.obj 12 0 0 0 1 1 1 none\n";
constexpr std::string_view kHeadLine = "asset cat_head models/cat_head.obj 60 0 0 0 1 1 1 none\n";
constexpr std::string_view kTailLine = "asset cat_tail models/cat_tail.obj 12 0 0 0 1 1 1 none\n";

// The smallest kit a cat can be built from: positions crate 0, body 1, head 2, tail 3.
std::string rigKitText() {
    std::string text;
    for (const std::string_view line :
         {kFillerLine, kBodyLine, kSocketLines, kHeadLine, kTailLine}) {
        text += line;
    }
    return text;
}

// A rig over kSkeleton, built the only way there is: CompanionRig::create on a kit. No model file
// is opened, so the models need not exist.
CompanionRig makeRig() {
    const TempDir tmp;
    Kit kit;
    if (!kit.load(tmp.write("rig.txt", rigKitText()))) {
        std::abort();
    }
    const std::optional<CompanionRig> rig = CompanionRig::create(kit);
    if (!rig) {
        std::abort();
    }
    return *rig;
}

} // namespace

// ------------------------------------------------------------------ CompanionRig::create
TEST_CASE("CompanionRig::create resolves the sockets and the three part meshes from the kit",
          "[game][companion]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("the part meshes are the kit positions, indexed by Part") {
        REQUIRE(kit.load(tmp.write("rig.txt", rigKitText())));
        const std::optional<CompanionRig> rig = CompanionRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const std::array<game::AssetId, CompanionRig::kPartCount>& meshes = rig->meshes();
            CHECK(meshes.at(static_cast<std::size_t>(Part::Body)) == 1);
            CHECK(meshes.at(static_cast<std::size_t>(Part::Head)) == 2);
            CHECK(meshes.at(static_cast<std::size_t>(Part::Tail)) == 3);
        }
    }
    SECTION("a missing socket: nullopt and a reason on stderr") {
        std::string text{kBodyLine}; // no attach lines
        text += kHeadLine;
        text += kTailLine;
        REQUIRE(kit.load(tmp.write("bare.txt", text)));
        CHECK_FALSE(CompanionRig::create(kit).has_value());
        CHECK(capture.str() == kSocketsMessage); // fromKit's line, and nothing added to it
    }
    SECTION("a missing part asset: nullopt and the reason names it") {
        std::string text{kBodyLine};
        text += kSocketLines;
        text += kHeadLine; // no cat_tail
        REQUIRE(kit.load(tmp.write("tailless.txt", text)));
        CHECK_FALSE(CompanionRig::create(kit).has_value());
        // Kit::resolve's line, and nothing added to it.
        CHECK(capture.str() == "game: kit has no asset called 'cat_tail' for the companion\n");
    }
    SECTION("the real kit builds a rig") {
        REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));
        const std::optional<CompanionRig> rig = CompanionRig::create(kit);
        CHECK(capture.str().empty());
        REQUIRE(rig.has_value());
        if (rig) {
            const game::KitAsset* body = kit.find("cat_body");
            REQUIRE(body != nullptr);
            CHECK(rig->meshes().at(static_cast<std::size_t>(Part::Body)) ==
                  (body != nullptr ? body->index : 0));
        }
    }
}

// ------------------------------------------------------------------ CatSkeleton
TEST_CASE("CatSkeleton::fromKit reads the neck and tail sockets", "[game][companion][assets]") {
    Kit kit;
    CaptureStderr capture;
    REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));

    const std::optional<CatSkeleton> loaded = CatSkeleton::fromKit(kit);
    REQUIRE(loaded.has_value());
    const CatSkeleton skeleton =
        loaded.value_or(CatSkeleton{}); // value_or: tidy cannot see REQUIRE
    CHECK(skeleton.neck == kSkeleton.neck);
    CHECK(skeleton.tail == kSkeleton.tail);
    CHECK(capture.str().empty()); // silent on success

    // Head forward (+z in model space), tail at the back, both on the spine.
    CHECK(skeleton.neck.z > 0.0F);
    CHECK(skeleton.tail.z < 0.0F);
    CHECK(skeleton.neck.x == 0.0F);
    CHECK(skeleton.tail.x == 0.0F);
}

TEST_CASE("CatSkeleton::fromKit says what the body needs when a socket is missing",
          "[game][companion]") {
    const TempDir tmp;
    Kit kit;
    CaptureStderr capture;

    SECTION("a kit that was never loaded") {
        CHECK_FALSE(CatSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage);
    }
    SECTION("the body without attach lines") {
        REQUIRE(kit.load(tmp.write("plain.txt", kBodyLine)));
        CHECK_FALSE(CatSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage);
    }
    SECTION("neck only") {
        REQUIRE(kit.load(
            tmp.write("neck.txt", std::string(kBodyLine) + "attach cat_body neck 0 0.32 0.2\n")));
        CHECK_FALSE(CatSkeleton::fromKit(kit).has_value());
        CHECK(capture.str() == kSocketsMessage); // one line, whichever socket it is
    }
    SECTION("both") {
        const std::string text = std::string(kBodyLine) + "attach cat_body neck 0 0.32 0.2\n" +
                                 "attach cat_body tail 0 0.3 -0.26\n";
        REQUIRE(kit.load(tmp.write("both.txt", text)));
        const std::optional<CatSkeleton> s = CatSkeleton::fromKit(kit);
        REQUIRE(s.has_value());
        CHECK(s.value_or(CatSkeleton{}).tail == math::Vec3(0.0F, 0.3F, -0.26F));
        CHECK(capture.str().empty()); // silent on success
    }
}

// ------------------------------------------------------------------ the standing pose
TEST_CASE("CompanionRig::pose stands the cat at x() on the floor, facing -z", "[game][companion]") {
    CompanionRig rig = makeRig();
    rig.reset(2.0F); // player in the right lane
    REQUIRE(rig.phase() == 0.0F);
    REQUIRE(rig.tailPhase() == 0.0F);
    REQUIRE_THAT(rig.x(), within(2.0F + CompanionRig::kOffsetX));

    const float floorY = 1.0F;
    const float z = -30.0F + CompanionRig::kOffsetZ;
    const auto m = rig.pose(floorY, z);
    const math::Vec3 feet(rig.x(), floorY, z);

    SECTION("the body pivot is the feet point; at phase 0 there is no bob") {
        checkVec(pivot(m, Part::Body), feet);
    }
    SECTION("the body faces -z: the model's +z (the head end) points down the track") {
        const math::Vec3 forward =
            math::transformDirection(part(m, Part::Body), math::Vec3(0.0F, 0.0F, 1.0F));
        checkVec(forward, math::Vec3(0.0F, 0.0F, -1.0F));
        const math::Vec3 up =
            math::transformDirection(part(m, Part::Body), math::Vec3(0.0F, 1.0F, 0.0F));
        checkVec(up, math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("the head hangs from the neck socket, ahead of the body; the tail behind") {
        // The yaw maps model +z to world -z, so the neck's +0.2 ends up 0.2 m further down the
        // track and the tail's -0.26 ends up 0.26 m toward the camera.
        checkVec(pivot(m, Part::Head), feet + math::Vec3(0.0F, 0.32F, -0.2F));
        checkVec(pivot(m, Part::Tail), feet + math::Vec3(0.0F, 0.3F, 0.26F));
    }
    SECTION("at tail phase 0 the tail stands straight up") {
        const math::Vec3 tip =
            math::transformPoint(part(m, Part::Tail), math::Vec3(0.0F, kTailLength, 0.0F));
        checkVec(tip, pivot(m, Part::Tail) + math::Vec3(0.0F, kTailLength, 0.0F));
    }
    SECTION("every part is a rigid transform") {
        for (std::size_t i = 0; i < CompanionRig::kPartCount; ++i) {
            const math::Mat4& p = m.at(i);
            const math::Vec3 x = math::transformDirection(p, math::Vec3(1.0F, 0.0F, 0.0F));
            const math::Vec3 y = math::transformDirection(p, math::Vec3(0.0F, 1.0F, 0.0F));
            const math::Vec3 z3 = math::transformDirection(p, math::Vec3(0.0F, 0.0F, 1.0F));
            CHECK_THAT(math::dot(x, x), within(1.0));
            CHECK_THAT(math::dot(y, y), within(1.0));
            CHECK_THAT(math::dot(z3, z3), within(1.0));
            CHECK_THAT(math::dot(x, y), within(0.0));
            CHECK_THAT(math::dot(y, z3), within(0.0));
            CHECK(p.at(3, 3) == 1.0F);
        }
    }
}

// ------------------------------------------------------------------ the lane follow
TEST_CASE("CompanionRig::update chases the player's x with a kLaneLag time constant",
          "[game][companion]") {
    CompanionRig rig = makeRig();
    rig.reset(0.0F);
    REQUIRE_THAT(rig.x(), within(CompanionRig::kOffsetX));

    SECTION("one time constant closes 1 - 1/e of the gap, whatever the frame rate") {
        rig.update(CompanionRig::kLaneLag, 0.0F, 2.0F); // one 80 ms step
        const float oneStep = rig.x();
        CHECK_THAT(oneStep, within(CompanionRig::kOffsetX + (2.0F * (1.0F - std::exp(-1.0F)))));

        CompanionRig fine = makeRig();
        fine.reset(0.0F);
        for (int i = 0; i < 80; ++i) { // the same 80 ms in 1 ms steps
            fine.update(0.001F, 0.0F, 2.0F);
        }
        CHECK_THAT(fine.x(), within(oneStep, 1e-4));
    }
    SECTION("it arrives: after one second it is within a millimetre of the target") {
        for (int i = 0; i < 60; ++i) {
            rig.update(kDt, 0.0F, -2.0F);
        }
        CHECK_THAT(rig.x(), within(-2.0F + CompanionRig::kOffsetX, 1e-3));
    }
    SECTION("it lags: after one 60 Hz frame it has moved only a fraction of the way") {
        rig.update(kDt, 0.0F, 2.0F);
        const float moved = rig.x() - CompanionRig::kOffsetX;
        CHECK(moved > 0.3F); // 1 - exp(-1/4.8) = 0.188 of 2 m
        CHECK(moved < 0.45F);
    }
    SECTION("a zero delta time leaves x alone") {
        rig.update(0.0F, 0.0F, 2.0F);
        CHECK_THAT(rig.x(), within(CompanionRig::kOffsetX));
    }
    SECTION("reset snaps instead of easing") {
        rig.reset(2.0F);
        CHECK_THAT(rig.x(), within(2.0F + CompanionRig::kOffsetX));
        rig.reset(-2.0F);
        CHECK_THAT(rig.x(), within(-2.0F + CompanionRig::kOffsetX));
    }
}

// ------------------------------------------------------------------ bob and wag
TEST_CASE("CompanionRig bobs with the distance run and wags on the clock", "[game][companion]") {
    CompanionRig rig = makeRig();
    rig.reset(0.0F);
    const float floorY = 0.0F;
    const float z = 0.0F;

    SECTION(
        "the bob phase is distance-driven: one kStrideLength per cycle, frozen without travel") {
        rig.update(kDt, CompanionRig::kStrideLength / 4.0F, 0.0F);
        CHECK_THAT(rig.phase(), within(kTau / 4.0F));
        for (int i = 0; i < 120; ++i) {
            rig.update(kDt, 0.0F, 0.0F); // two seconds standing still
        }
        CHECK_THAT(rig.phase(), within(kTau / 4.0F));
        rig.update(kDt, 3.0F * CompanionRig::kStrideLength / 4.0F, 0.0F);
        CHECK_THAT(rig.phase(), within(0.0, 1e-4)); // wrapped
    }
    SECTION("both phases stay in [0, 2π) for large steps") {
        for (const float step : {10.0F, 100.0F, -3.3F, 0.8F}) {
            rig.update(5.0F, step, 0.0F);
            INFO(step);
            CHECK(rig.phase() >= 0.0F);
            CHECK(rig.phase() < kTau);
            CHECK(rig.tailPhase() >= 0.0F);
            CHECK(rig.tailPhase() < kTau);
        }
    }
    SECTION("the body rises by kBob at the quarter cycle, never dips below the floor") {
        rig.update(0.0F, CompanionRig::kStrideLength / 4.0F, 0.0F);
        CHECK_THAT(pivot(rig.pose(floorY, z), Part::Body).y, within(CompanionRig::kBob));
        float lowest = 1.0F;
        float highest = -1.0F;
        CompanionRig sweep = makeRig();
        sweep.reset(0.0F);
        for (int i = 0; i < 200; ++i) {
            sweep.update(0.0F, CompanionRig::kStrideLength / 100.0F, 0.0F);
            const float y = pivot(sweep.pose(floorY, z), Part::Body).y;
            lowest = std::min(lowest, y);
            highest = std::max(highest, y);
        }
        CHECK_THAT(lowest, within(0.0, 1e-3));
        CHECK_THAT(highest, within(CompanionRig::kBob, 1e-4));
    }
    SECTION("the head nods with the stride") {
        rig.update(0.0F, CompanionRig::kStrideLength / 4.0F, 0.0F);
        const auto m = rig.pose(floorY, z);
        const math::Vec3 nose =
            math::transformPoint(part(m, Part::Head), math::Vec3(0.0F, 0.0F, 0.2F));
        const math::Vec3 neck = pivot(m, Part::Head);
        // Rx(kHeadNod) tips a +z offset by sin(kHeadNod) in y.
        CHECK_THAT(std::abs(nose.y - neck.y), within(0.2F * std::sin(CompanionRig::kHeadNod)));
    }
    SECTION("the tail wags on time alone: kTailRate radians per second, about the spine") {
        rig.update(math::kPi / 2.0F / CompanionRig::kTailRate, 0.0F, 0.0F); // a quarter wag
        CHECK_THAT(rig.tailPhase(), within(math::kPi / 2.0F));
        const auto m = rig.pose(floorY, z);
        const math::Vec3 base = pivot(m, Part::Tail);
        const math::Vec3 tip =
            math::transformPoint(part(m, Part::Tail), math::Vec3(0.0F, kTailLength, 0.0F));
        // Rz swings the tip sideways (x) and lowers it; z stays on the spine.
        CHECK_THAT(std::abs(tip.x - base.x),
                   within(kTailLength * std::sin(CompanionRig::kTailSwing)));
        CHECK_THAT(tip.y - base.y, within(kTailLength * std::cos(CompanionRig::kTailSwing)));
        CHECK_THAT(tip.z, within(base.z));
    }
    SECTION("the tail keeps wagging while the cat stands still") {
        const float before = rig.tailPhase();
        rig.update(kDt, 0.0F, 0.0F);
        CHECK(rig.tailPhase() > before);
    }
    SECTION("reset centres the tail and zeroes the bob") {
        rig.update(0.3F, 0.5F, 1.0F);
        REQUIRE(rig.tailPhase() > 0.0F);
        REQUIRE(rig.phase() > 0.0F);
        rig.reset(0.0F);
        CHECK(rig.phase() == 0.0F);
        CHECK(rig.tailPhase() == 0.0F);
        CHECK(rig.pose(floorY, z) == makeRig().pose(floorY, z));
    }
}

// ------------------------------------------------------------------ per frame cost
TEST_CASE("CompanionRig::update and pose never allocate", "[game][companion]") {
    CompanionRig rig = makeRig();
    rig.reset(0.0F);

    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        rig.update(kDt, 0.15F, i % 120 < 60 ? 2.0F : -2.0F);
        const auto m = rig.pose(0.0F, -12.0F);
        CHECK(m.at(0).at(3, 3) == 1.0F);
    }
    CHECK(g_allocations == before);
}
