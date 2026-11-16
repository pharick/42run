// game/rig/leg.hpp: solveLeg, the two-bone inverse kinematics the runner's legs and the kitten's
// four share. Pure maths: no rig, no kit. The angles are checked by running them forward again, hip
// to knee to ankle, and seeing where the ankle lands.

#include "engine/math/constants.hpp"
#include "game/rig/leg.hpp"
#include "support/rig.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <utility>

using game::LegAngles;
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
