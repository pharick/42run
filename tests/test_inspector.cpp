// M3.8: game::Inspector, the orbit walk. Enter on the slot under the player, orbit it with the
// camera's own clamps, step along the ring, draw the collider boxes. The unit cube it draws with
// is uploaded through support/fake_gl.hpp; the obstacle field for render() comes from the real
// kit and the shipped pattern set.

#include "engine/camera.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"
#include "game/aabb.hpp"
#include "game/chunk.hpp"
#include "game/input.hpp"
#include "game/inspector.hpp"
#include "game/kit.hpp"
#include "game/obstacles.hpp"
#include "game/player.hpp"
#include "game/track.hpp"
#include "game/tuning.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <vector>

namespace fs = std::filesystem;
using engine::Renderer;
using game::InspectInput;
using game::Inspector;
using game::PlacedChunk;

namespace {

using fakegl::g;

} // namespace

namespace {

constexpr float kFar = 80.0F;

// Nine slots from the start line down -z, slot i spanning [-12 (i + 1), -12 i), floors rising by
// `step` per slot so the aim height is visibly per slot. No prefab: the inspector reads edges and
// the floor only.
std::vector<PlacedChunk> ring(float step = 0.0F) {
    std::vector<PlacedChunk> out;
    out.reserve(game::Track::kChunkCount);
    for (std::size_t i = 0; i < game::Track::kChunkCount; ++i) {
        out.push_back(PlacedChunk{.zStart = -12.0F * static_cast<float>(i + 1),
                                  .baseY = step * static_cast<float>(i),
                                  .prefab = nullptr});
    }
    return out;
}

float eyeDistance(const Inspector& inspector) {
    const engine::Camera c = inspector.camera(kFar);
    return math::length(c.position - c.target);
}

} // namespace

TEST_CASE("Inspector starts inactive with the wireframes on", "[game][inspector]") {
    fakegl::install();
    const Inspector inspector;
    CHECK_FALSE(inspector.active());
    CHECK(inspector.wireframes());
    STATIC_CHECK(Inspector::kDistance == 18.0F);
    STATIC_CHECK(Inspector::kHeight == 1.5F);
    STATIC_CHECK(Inspector::kZoomPerNotch < 1.0F);
}

TEST_CASE("Inspector::toggle enters on the slot that contains the player and aims at its centre",
          "[game][inspector]") {
    fakegl::install();
    Inspector inspector;
    const std::vector<PlacedChunk> slots = ring(0.5F);

    SECTION("z -30 is slot 2: target at its midpoint, kHeight over its floor, kDistance away") {
        inspector.toggle(slots, -30.0F);
        REQUIRE(inspector.active());
        CHECK(inspector.slot() == 2);
        const engine::Camera c = inspector.camera(kFar);
        CHECK(c.target == math::Vec3(0.0F, 1.0F + Inspector::kHeight, -30.0F));
        CHECK_THAT(static_cast<double>(eyeDistance(inspector)),
                   Catch::Matchers::WithinAbs(static_cast<double>(Inspector::kDistance), 1e-3));
        CHECK(c.position.y > c.target.y); // the default pitch looks down on the slot
        CHECK(c.zFar == kFar);
        CHECK(c.up == math::Vec3(0.0F, 1.0F, 0.0F));
    }
    SECTION("the entry edge belongs to the slot, the far edge to the next one") {
        inspector.toggle(slots, -24.0F); // zEnd of slot 2, zStart of slot 1
        REQUIRE(inspector.active());
        CHECK(inspector.slot() == 1);
    }
    SECTION("no slot contains the player: nothing happens") {
        inspector.toggle(slots, 5.0F); // ahead of the start line, behind every slot
        CHECK_FALSE(inspector.active());
        inspector.toggle(slots, -500.0F);
        CHECK_FALSE(inspector.active());
    }
    SECTION("toggle again leaves, leave() leaves, and the wireframe flag survives both") {
        inspector.toggle(slots, -30.0F);
        inspector.update(InspectInput{.toggleWireframe = true}, slots);
        CHECK_FALSE(inspector.wireframes());
        inspector.toggle(slots, -30.0F);
        CHECK_FALSE(inspector.active());
        CHECK_FALSE(inspector.wireframes());
        inspector.toggle(slots, -30.0F);
        inspector.leave();
        CHECK_FALSE(inspector.active());
        CHECK_FALSE(inspector.wireframes());
    }
    SECTION("entering again resets the distance a zoom changed, keeps the angles") {
        inspector.toggle(slots, -30.0F);
        inspector.update(InspectInput{.orbitYaw = 0.3F, .zoom = 0.5F}, slots);
        const engine::Camera zoomed = inspector.camera(kFar);
        inspector.leave();
        inspector.toggle(slots, -30.0F);
        CHECK_THAT(static_cast<double>(eyeDistance(inspector)),
                   Catch::Matchers::WithinAbs(static_cast<double>(Inspector::kDistance), 1e-3));
        // Same direction from the target as before, scaled back out.
        const engine::Camera again = inspector.camera(kFar);
        const math::Vec3 a = math::normalize(zoomed.position - zoomed.target);
        const math::Vec3 b = math::normalize(again.position - again.target);
        CHECK(std::fabs(a.x - b.x) < 1e-5F);
        CHECK(std::fabs(a.y - b.y) < 1e-5F);
        CHECK(std::fabs(a.z - b.z) < 1e-5F);
    }
}

TEST_CASE("Inspector::update: the slot step walks the ring and wraps", "[game][inspector]") {
    fakegl::install();
    Inspector inspector;
    const std::vector<PlacedChunk> slots = ring(0.25F);
    inspector.toggle(slots, -6.0F);
    REQUIRE(inspector.slot() == 0);

    for (std::size_t step = 1; step <= slots.size(); ++step) {
        inspector.update(InspectInput{.nextSlot = true}, slots);
        const std::size_t expected = step % slots.size();
        INFO("step " << step);
        CHECK(inspector.slot() == expected);
        const engine::Camera c = inspector.camera(kFar);
        CHECK(c.target.z == (slots[expected].zStart + slots[expected].zEnd()) * 0.5F);
        CHECK(c.target.y == slots[expected].baseY + Inspector::kHeight);
    }
    SECTION("a frame without the step keeps the slot") {
        inspector.update(InspectInput{}, slots);
        CHECK(inspector.slot() == 0);
    }
    SECTION("an empty ring is a no-op, not a division by zero") {
        inspector.update(InspectInput{.nextSlot = true}, {});
        CHECK(inspector.slot() == 0);
    }
    SECTION("nothing moves while inactive") {
        inspector.leave();
        const engine::Camera before = inspector.camera(kFar);
        inspector.update(InspectInput{.nextSlot = true, .orbitYaw = 1.0F, .zoom = 0.5F}, slots);
        CHECK(inspector.slot() == 0);
        CHECK(inspector.camera(kFar).position == before.position);
    }
}

TEST_CASE("Inspector::update: orbit deltas go through the camera's clamps", "[game][inspector]") {
    fakegl::install();
    Inspector inspector;
    const std::vector<PlacedChunk> slots = ring();
    inspector.toggle(slots, -30.0F);
    const engine::Camera start = inspector.camera(kFar);

    SECTION("positive yaw moves the eye toward +x, positive pitch raises it") {
        inspector.update(InspectInput{.orbitYaw = 0.2F}, slots);
        const engine::Camera yawed = inspector.camera(kFar);
        CHECK(yawed.position.x > start.position.x);
        CHECK(yawed.position.y == start.position.y);
        inspector.update(InspectInput{.orbitPitch = 0.2F}, slots);
        const engine::Camera pitched = inspector.camera(kFar);
        CHECK(pitched.position.y > yawed.position.y);
        CHECK_THAT(static_cast<double>(eyeDistance(inspector)),
                   Catch::Matchers::WithinAbs(static_cast<double>(Inspector::kDistance), 1e-3));
    }
    SECTION("the pitch stops at 89 degrees: the eye never passes over the target") {
        for (int i = 0; i < 100; ++i) {
            inspector.update(InspectInput{.orbitPitch = 0.5F}, slots);
        }
        const engine::Camera top = inspector.camera(kFar);
        CHECK(top.position.y < top.target.y + Inspector::kDistance);
        CHECK(top.position.y > top.target.y + (0.99F * Inspector::kDistance));
        inspector.update(InspectInput{.orbitPitch = -100.0F}, slots);
        const engine::Camera bottom = inspector.camera(kFar);
        CHECK(bottom.position.y > bottom.target.y - Inspector::kDistance);
    }
    SECTION("zoom multiplies the distance and clamps at the camera's limits") {
        inspector.update(InspectInput{.zoom = 0.5F}, slots);
        CHECK_THAT(
            static_cast<double>(eyeDistance(inspector)),
            Catch::Matchers::WithinAbs(0.5 * static_cast<double>(Inspector::kDistance), 1e-3));
        for (int i = 0; i < 20; ++i) {
            inspector.update(InspectInput{.zoom = 0.5F}, slots);
        }
        CHECK_THAT(static_cast<double>(eyeDistance(inspector)),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(engine::OrbitCamera{}.minDistance), 1e-3));
        for (int i = 0; i < 20; ++i) {
            inspector.update(InspectInput{.zoom = 2.0F}, slots);
        }
        CHECK_THAT(static_cast<double>(eyeDistance(inspector)),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(engine::OrbitCamera{}.maxDistance), 1e-3));
    }
    SECTION("a zoom of 1 and no deltas is a still frame") {
        inspector.update(InspectInput{}, slots);
        CHECK(inspector.camera(kFar).position == start.position);
    }
}

TEST_CASE("Inspector::render submits the player box and every live obstacle box",
          "[game][inspector][assets]") {
    fakegl::install();
    std::optional<Renderer> renderer = Renderer::create(platform::fs::assetRoot());
    REQUIRE(renderer.has_value());
    game::Kit kit;
    std::optional<game::GameTuning> tuning;
    {
        const CaptureStderr capture;
        REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));
        tuning = game::loadTuning(fs::path(platform::fs::assetRoot()) / "tuning.txt");
    }
    REQUIRE(tuning.has_value());
    std::optional<game::ObstacleField> created = game::ObstacleField::create(
        kit, tuning.value_or(game::GameTuning{}).spawn, game::PlayerTuning{}.maxJumpTop(), 3);
    if (!created) {
        std::abort(); // no value_or: the field has no default; clang-tidy sees the abort
    }
    const game::ObstacleField& field = *created;
    const std::vector<PlacedChunk> slots = ring();
    // The field needs prefabs to fill; nothing to draw is the honest state of a bare ring, so
    // the live count is checked against whatever the fill produced, zero included.
    const game::Aabb playerBox{.min = math::Vec3(-0.2F, 0.0F, -30.2F),
                               .max = math::Vec3(0.2F, 1.7F, -29.8F)};
    Inspector inspector;
    const auto wireframesDrawn = [&] {
        renderer->beginFrame(800, 600, inspector.camera(kFar));
        inspector.render(*renderer, playerBox, field);
        return renderer->endFrame().wireframes;
    };

    SECTION("nothing while inactive") {
        CHECK(wireframesDrawn() == 0);
    }
    SECTION("active: one box per live obstacle plus the player's; off switches them all off") {
        inspector.toggle(slots, -30.0F);
        REQUIRE(inspector.active());
        CHECK(static_cast<std::size_t>(wireframesDrawn()) == 1 + field.liveCount());
        inspector.update(InspectInput{.toggleWireframe = true}, slots);
        CHECK(wireframesDrawn() == 0);
        inspector.update(InspectInput{.toggleWireframe = true}, slots);
        CHECK(static_cast<std::size_t>(wireframesDrawn()) == 1 + field.liveCount());
    }
    SECTION("the boxes are the colliders: the player's model matrix spans its Aabb") {
        inspector.toggle(slots, -30.0F);
        g.modelMatrices.clear();
        (void)wireframesDrawn();
        REQUIRE_FALSE(g.modelMatrices.empty());
        const math::Mat4& m = g.modelMatrices.front();
        CHECK(math::transformPoint(m, math::Vec3(0.0F, 0.0F, 0.0F)) == playerBox.min);
        CHECK(math::transformPoint(m, math::Vec3(1.0F, 1.0F, 1.0F)) == playerBox.max);
    }
}
