// game/rig/leg.hpp: solveLeg, the two-bone inverse kinematics the runner's legs and the kitten's
// four share, and strideAt, the path of a foot through one stride that both gaits follow. Pure
// maths: no rig, no kit. The angles are checked by running them forward again, hip to knee to
// ankle, and seeing where the ankle lands.

#include "engine/math/constants.hpp"
#include "game/rig/leg.hpp"
#include "support/rig.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <utility>

using game::LegAngles;
using game::strideAt;
using game::StridePoint;
using rig::deg;
using rig::within;

namespace {

// The runner's bones, as test_runner.cpp has them; any pair would do.
constexpr float kThigh = 0.375F; // hip to knee
constexpr float kShin = 0.34F;   // knee to ankle

// Where the leg's own maths puts the ankle against the hip: forward and down, m, from the two
// angles solveLeg returns (the thigh from straight down, positive back; the knee's bend).
std::pair<float, float> ankleOf(LegAngles leg) {
    const float forward =
        (-kThigh * std::sin(leg.thigh)) - (kShin * std::sin(leg.thigh + leg.knee));
    const float down = (kThigh * std::cos(leg.thigh)) + (kShin * std::cos(leg.thigh + leg.knee));
    return {forward, down};
}

} // namespace

TEST_CASE("solveLeg puts the ankle where it is asked to", "[game][leg]") {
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

// ------------------------------------------------------------------ the stride
TEST_CASE("strideAt: a foot planted, then swung, back to where it landed", "[game][leg]") {
    // The runner's stride and the kitten's, as their rigs have them.
    const auto [stride, contact] = GENERATE(table<float, float>({{3.2F, 0.5F}, {1.4F, 0.14F}}));
    INFO("stride " << stride << " m, contact " << contact << " m");
    const float planted = contact / stride; // the share of the cycle on the ground
    const float half = 0.5F * contact;

    SECTION("it lands half the contact ahead of the hip, on the ground") {
        const StridePoint landing = strideAt(0.0F, stride, contact);
        CHECK_THAT(landing.forward, within(half));
        CHECK(landing.arc == 0.0F);
    }
    SECTION("planted, it goes back by exactly the ground covered and never lifts") {
        for (int i = 0; i <= 10; ++i) {
            const float u = planted * 0.099F * static_cast<float>(i);
            const StridePoint foot = strideAt(u, stride, contact);
            CHECK_THAT(foot.forward, within(half - (stride * u)));
            CHECK(foot.arc == 0.0F);
        }
    }
    SECTION("the swing begins where the contact ended and ends where the next one begins") {
        const float eps = 1.0e-4F;
        CHECK_THAT(strideAt(planted - eps, stride, contact).forward, within(-half, 1e-3));
        CHECK_THAT(strideAt(planted + eps, stride, contact).forward, within(-half, 1e-3));
        CHECK_THAT(strideAt(1.0F - eps, stride, contact).forward, within(half, 1e-3));
    }
    SECTION("the arc is 0 at both ends of the swing and 1 in its middle") {
        CHECK_THAT(strideAt(planted, stride, contact).arc, within(0.0F));
        CHECK_THAT(strideAt(0.5F * (planted + 1.0F), stride, contact).arc, within(1.0F));
        CHECK_THAT(strideAt(0.99999F, stride, contact).arc, within(0.0F, 1e-3));
        for (int i = 1; i < 10; ++i) {
            const float u = planted + ((1.0F - planted) * 0.1F * static_cast<float>(i));
            CHECK(strideAt(u, stride, contact).arc > 0.0F);
        }
    }
    SECTION("it leaves the ground and meets it again at the ground's own speed") {
        // Planted, the foot moves back at `stride` m per cycle. The swing must start and end
        // at that speed, or the foot would slip as it lifts and as it lands.
        const float du = 1.0e-3F;
        const auto speedAt = [&](float u) {
            return (strideAt(u + du, stride, contact).forward -
                    strideAt(u, stride, contact).forward) /
                   du;
        };
        CHECK_THAT(speedAt(planted), within(-stride, 0.05 * static_cast<double>(stride)));
        CHECK_THAT(speedAt(1.0F - (2.0F * du)),
                   within(-stride, 0.05 * static_cast<double>(stride)));
        // And in between it goes forward: the foot overtakes the hip.
        CHECK(speedAt(0.5F * (planted + 1.0F)) > 0.0F);
    }
}
