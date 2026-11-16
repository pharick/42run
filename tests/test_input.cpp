// M4.2: game::mergeInput keeps a frame's input until a fixed step consumes it. The loop cases
// replay main's frame loop over a Player: a press on a frame with no step still lands, and a
// lane change is the same whatever frame rate feeds the accumulator.

#include "engine/time/fixed_step.hpp"
#include "game/play/input.hpp"
#include "game/play/player.hpp"

#include <catch2/catch_amalgamated.hpp>

using engine::FixedStep;
using game::Input;
using game::mergeInput;
using game::Player;
using game::PlayerState;

namespace {

/** Where a player stands after a run of fixed steps. */
struct Outcome {
    float x{0.0F};
    float y{0.0F};
    int lane{0};
};

// Main's loop at one frame every `frameSeconds`: `first` arrives on the first frame, nothing after
// it, and the run stops after exactly `stepTarget` steps.
Outcome runFrames(float frameSeconds, int stepTarget, const Input& first) {
    FixedStep fixedStep;
    Player player;
    Input pending{};
    Input fresh = first;
    int steps = 0;
    while (steps < stepTarget) {
        pending = mergeInput(pending, fresh);
        fresh = Input{};
        for (int due = fixedStep.consume(frameSeconds); due > 0 && steps < stepTarget; --due) {
            player.update(fixedStep.stepSeconds(), pending.play);
            pending = Input{};
            ++steps;
        }
    }
    return Outcome{.x = player.x(), .y = player.y(), .lane = player.lane()};
}

} // namespace

TEST_CASE("mergeInput with a neutral input is the identity", "[game][input]") {
    const Input some{
        .menu = {.confirm = true, .back = false, .resume = true},
        .play = {.left = true, .right = false, .jump = true, .pause = false},
        .inspect = {.nextSlot = true,
                    .toggleWireframe = false,
                    .orbitYaw = 0.25F,
                    .orbitPitch = -0.5F,
                    .zoom = 0.5F},
        .toggleInspect = true,
    };
    for (const Input& merged : {mergeInput(some, Input{}), mergeInput(Input{}, some)}) {
        CHECK(merged.play.left);
        CHECK_FALSE(merged.play.right);
        CHECK(merged.play.jump);
        CHECK_FALSE(merged.play.pause);
        CHECK(merged.menu.confirm);
        CHECK_FALSE(merged.menu.back);
        CHECK(merged.menu.resume);
        CHECK(merged.inspect.nextSlot);
        CHECK_FALSE(merged.inspect.toggleWireframe);
        CHECK(merged.inspect.orbitYaw == 0.25F);
        CHECK(merged.inspect.orbitPitch == -0.5F);
        CHECK(merged.inspect.zoom == 0.5F);
        CHECK(merged.toggleInspect);
    }

    const Input neutral = mergeInput(Input{}, Input{});
    CHECK_FALSE((neutral.play.left || neutral.play.right || neutral.play.jump));
    CHECK_FALSE((neutral.play.pause || neutral.inspect.nextSlot));
    CHECK_FALSE((neutral.menu.confirm || neutral.menu.back || neutral.menu.resume));
    CHECK_FALSE((neutral.inspect.toggleWireframe || neutral.toggleInspect));
    CHECK(neutral.inspect.orbitYaw == 0.0F);
    CHECK(neutral.inspect.orbitPitch == 0.0F);
    CHECK(neutral.inspect.zoom == 1.0F); // a factor: the neutral zoom is 1, not 0
}

TEST_CASE("mergeInput ors the edges, adds the orbit and multiplies the zoom", "[game][input]") {
    const Input held{
        .menu = {.back = true},
        .play = {.left = true, .jump = true},
        .inspect = {.nextSlot = true, .orbitYaw = 0.25F, .orbitPitch = 0.5F, .zoom = 0.5F},
    };
    const Input fresh{
        .menu = {.confirm = true, .resume = true},
        .play = {.right = true, .pause = true},
        .inspect = {.toggleWireframe = true, .orbitYaw = 0.5F, .orbitPitch = -0.25F, .zoom = 0.5F},
        .toggleInspect = true,
    };
    const Input merged = mergeInput(held, fresh);

    CHECK(merged.play.left);
    CHECK(merged.play.right);
    CHECK(merged.play.jump);
    CHECK(merged.play.pause);
    CHECK(merged.menu.confirm);
    CHECK(merged.menu.back);
    CHECK(merged.menu.resume); // Escape on a frame with no step still resumes the pause
    CHECK(merged.inspect.nextSlot);
    CHECK(merged.inspect.toggleWireframe);
    CHECK(merged.toggleInspect);
    CHECK(merged.inspect.orbitYaw == 0.75F);
    CHECK(merged.inspect.orbitPitch == 0.25F);
    CHECK(merged.inspect.zoom == 0.25F);
}

TEST_CASE("A press on a frame that runs no step reaches the next step", "[game][input][step]") {
    FixedStep fixedStep;
    Player player;
    const float frameSeconds = 1.0F / 144.0F; // shorter than a step: the first frame runs none

    Input pending = mergeInput(Input{}, Input{.play = {.right = true, .jump = true}});
    REQUIRE(fixedStep.consume(frameSeconds) == 0);
    CHECK(player.lane() == 0);

    pending = mergeInput(pending, Input{}); // the next poll has no edges: the held ones stay
    REQUIRE(fixedStep.consume(frameSeconds) == 1);
    player.update(fixedStep.stepSeconds(), pending.play);
    CHECK(player.lane() == 1);
    CHECK(player.state() == PlayerState::Airborne);
}

TEST_CASE("A press is applied once however many steps its frame runs", "[game][input][step]") {
    // 20 fps: six steps on the frame the press arrives. Two lanes over would be the bug.
    const Outcome slow = runFrames(1.0F / 20.0F, 6, Input{.play = {.right = true}});
    CHECK(slow.lane == 1);
}

TEST_CASE("A lane change and a jump are identical at 30 and 144 fps", "[game][input][step]") {
    const Input press{.play = {.right = true, .jump = true}};
    for (const int steps : {1, 12, 30, 60, 240}) {
        const Outcome at30 = runFrames(1.0F / 30.0F, steps, press);
        const Outcome at60 = runFrames(1.0F / 60.0F, steps, press);
        const Outcome at144 = runFrames(1.0F / 144.0F, steps, press);
        INFO("after " << steps << " steps");
        CHECK(at30.lane == 1);
        CHECK(at30.x == at144.x); // bit for bit: the same steps, whatever fed them
        CHECK(at30.y == at144.y);
        CHECK(at60.x == at144.x);
        CHECK(at60.y == at144.y);
        CHECK(at144.lane == 1);
    }
}
