// M3.5: collectibles - the pooled pickups, the rows, the score and the pops. Pure logic: the real
// chunk files are resolved against the loaded Kit by hand. The lane grid itself is covered in
// test_lanes; the obstacle spawner the rows avoid (M3.6) is built from the kit alone and is covered
// in test_obstacles. No GL.

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/player.hpp"
#include "game/tuning.hpp"
#include "game/world/aabb.hpp"
#include "game/world/chunk.hpp"
#include "game/world/kit.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/track.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/game_assets.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <vector>

using assets::LoadedChunk;
using game::ChunkPrefab;
using game::Kit;
using game::LaneOccupancy;
using game::PlacedChunk;

namespace {

// A slot whose entry edge is at `zEnd` (world), so chunk-local z = world z - zEnd.
PlacedChunk slotEndingAt(const ChunkPrefab& prefab, float zEnd, float baseY = 0.0F) {
    return PlacedChunk{.zStart = zEnd - ChunkPrefab::kLength, .baseY = baseY, .prefab = &prefab};
}

// The obstacle spawner the rows read lane occupancy from, over the real kit. The kit must outlive
// the field: the specs point into it.
class Spawner {
public:
    Spawner() {
        CaptureStderr capture;
        kit_ = assets::shippedKit();
        // The shipped rhythm with the shipped pattern set: since M3.7e the patterns live in
        // tuning.txt, so a SpawnTuning{} would spawn nothing.
        game::SpawnTuning spawn{};
        spawn.patterns = assets::shippedTuning().spawn.patterns;
        field_ = game::ObstacleField::create(kit_, spawn, game::PlayerTuning{}.maxJumpTop(), 0);
        REQUIRE(field_.has_value());
        if (field_) {
            field_->reset(0);
        }
    }

    // Nothing live: every cell of every slot reads Free.
    [[nodiscard]] const game::ObstacleField& empty() const {
        if (!field_) {
            std::abort();
        }
        return *field_;
    }
    // A copy filled over `slots` at full density, so that cells do get blocked.
    [[nodiscard]] game::ObstacleField dense(std::span<const PlacedChunk> slots) const {
        game::ObstacleField field = empty();
        field.reset(9);
        field.fill(slots, 8.0F, 1.0F, 1.0F);
        return field;
    }

private:
    Kit kit_;
    std::optional<game::ObstacleField> field_;
};

} // namespace

// ------------------------------------------------------------------ CollectibleField
namespace {

using game::Collectible;
using game::CollectibleField;
using game::CollectibleKind;
using game::kCollectibleKindCount;
using game::kCollectibleValues;

// A field over the real kit, built the only way there is: CollectibleField::create. The field
// keeps asset ids only, so the kit need not outlive it.
CollectibleField makeField(std::uint32_t seed) {
    Kit kit;
    CaptureStderr capture;
    if (!assets::loadKit(kit, assets::kitPath())) {
        std::abort();
    }
    const std::optional<CollectibleField> field = CollectibleField::create(kit, seed);
    if (!field) {
        std::abort();
    }
    return *field;
}

// Three real prefabs, kept alive for the slots that point at them, and the obstacle spawner.
struct Library {
    LoadedChunk straight = assets::loadedChunk(assets::chunkPath("straight"));
    LoadedChunk corridor = assets::loadedChunk(assets::chunkPath("narrow_corridor"));
    LoadedChunk stairs = assets::loadedChunk(assets::chunkPath("stairs"));
    Spawner spawner;
};

// A row of three slots down the track: straight [-24,-12), narrow_corridor [-36,-24),
// stairs [-48,-36) raised by baseY.
std::array<PlacedChunk, 3> threeSlots(const Library& lib, float stairsBaseY = 0.0F) {
    return {slotEndingAt(lib.straight.prefab, -12.0F), slotEndingAt(lib.corridor.prefab, -24.0F),
            slotEndingAt(lib.stairs.prefab, -36.0F, stairsBaseY)};
}

std::vector<const Collectible*> liveItems(const CollectibleField& field) {
    std::vector<const Collectible*> out;
    for (const Collectible& c : field.items()) {
        if (c.live) {
            out.push_back(&c);
        }
    }
    return out;
}

const PlacedChunk* slotOf(std::span<const PlacedChunk> slots, float z) {
    for (const PlacedChunk& s : slots) {
        if (s.contains(z)) {
            return &s;
        }
    }
    return nullptr;
}

// A player box that swallows the point `at`: half a metre each way.
game::Aabb boxAround(math::Vec3 at) {
    return {.min = at - math::Vec3(0.5F, 0.5F, 0.5F), .max = at + math::Vec3(0.5F, 0.5F, 0.5F)};
}

} // namespace

TEST_CASE("CollectibleField::reset leaves an empty field with score 0",
          "[game][collectibles][assets]") {
    CollectibleField field = makeField(0);
    field.reset(7);
    CHECK(field.score() == 0);
    CHECK(field.liveCount() == 0);
    CHECK(field.popCount() == 0);
    CHECK(field.items().size() == CollectibleField::kPoolSize);
}

TEST_CASE("CollectibleField::create resolves one mesh per kind from the kit",
          "[game][collectibles][assets]") {
    Kit kit;
    CaptureStderr capture;

    SECTION("the real kit: meshOf is the kit position of each kind's asset") {
        REQUIRE(assets::loadKit(kit, assets::kitPath()));
        const std::optional<CollectibleField> field = CollectibleField::create(kit, 3);
        CHECK(capture.str().empty());
        REQUIRE(field.has_value());
        if (field) {
            for (std::size_t i = 0; i < kCollectibleKindCount; ++i) {
                const game::KitAsset* asset = kit.find(game::kCollectibleAssets.at(i));
                INFO(game::kCollectibleAssets.at(i));
                REQUIRE(asset != nullptr);
                CHECK(field->meshOf(static_cast<CollectibleKind>(i)) ==
                      (asset != nullptr ? asset->index : 0));
            }
            CHECK(field->liveCount() == 0);
            CHECK(field->score() == 0);
        }
    }
    SECTION("a kit without the pickups: nullopt and the reason names the first one missing") {
        // An empty kit: `coin`, the first kind, is the one reported.
        CHECK_FALSE(CollectibleField::create(kit, 3).has_value());
        // Kit::resolve's line, and nothing added to it.
        CHECK(capture.str() == "game: kit has no asset called 'coin' for the collectibles\n");
    }
}

TEST_CASE("CollectibleField::fill lays rows only in cells the obstacles leave free, on the floor",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib, 2.0F);
    // Obstacles at full density over the same slots: the rows must thread between them.
    const game::ObstacleField obstacles = lib.spawner.dense(slots);
    REQUIRE(obstacles.liveCount() > 0);
    bool anyBlocked = false;
    for (const PlacedChunk& slot : slots) {
        anyBlocked = anyBlocked || !obstacles.occupancyOf(slot).allFree();
    }
    REQUIRE(anyBlocked);
    CollectibleField field = makeField(0);
    field.reset(1);
    field.fill(slots, obstacles);

    const std::vector<const Collectible*> live = liveItems(field);
    REQUIRE_FALSE(live.empty());
    for (const Collectible* c : live) {
        INFO("item at " << c->position.x << ", " << c->position.y << ", " << c->position.z);
        // In a lane.
        CHECK((c->position.x == -2.0F || c->position.x == 0.0F || c->position.x == 2.0F));
        // Inside one of the slots, at kHeight above that slot's floor (the stairs slot is raised
        // by 2 m and has its ramp).
        const PlacedChunk* slot = slotOf(slots, c->position.z);
        REQUIRE(slot != nullptr);
        CHECK_THAT(c->position.y,
                   Catch::Matchers::WithinAbs(static_cast<double>(slot->floorAt(c->position.z) +
                                                                  CollectibleField::kHeight),
                                              1e-5));
        // Never in a cell an obstacle occupies: the item sits at the centre of its cell.
        const int lane = static_cast<int>(c->position.x / 2.0F);
        const LaneOccupancy plan = obstacles.occupancyOf(*slot);
        const auto metre = static_cast<std::size_t>(plan.zEnd() - c->position.z);
        CHECK(plan.at(lane, metre) == game::CellKind::Free);
        CHECK_THAT(c->position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(plan.zOfCell(metre)), 1e-5));
        // Rows are items spaced kRowSpacing apart in one lane: every item has a row mate at
        // +-kRowSpacing in z unless it is alone because the pool ran out (it did not here).
        bool hasMate = false;
        for (const Collectible* d : live) {
            if (d != c && d->position.x == c->position.x &&
                std::fabs(std::fabs(d->position.z - c->position.z) -
                          CollectibleField::kRowSpacing) < 1e-4F) {
                hasMate = true;
            }
        }
        CHECK(hasMate);
    }

    SECTION("row size and spacing: items come in groups of kRowLength in one lane") {
        CHECK(live.size() % static_cast<std::size_t>(CollectibleField::kRowLength) == 0);
    }
    SECTION("the whole row shares one kind and ripples by kPhaseStep") {
        for (const Collectible* c : live) {
            for (const Collectible* d : live) {
                // Row mates are exactly kRowSpacing apart; rows of different segments are
                // 2 m apart at the closest, so compare neighbours only.
                if (d->position.x == c->position.x &&
                    std::fabs(std::fabs(d->position.z - c->position.z) -
                              CollectibleField::kRowSpacing) < 1e-4F) {
                    CHECK(d->kind == c->kind);
                }
            }
        }
        float maxPhase = 0.0F;
        for (const Collectible* c : live) {
            maxPhase = std::max(maxPhase, c->phase);
        }
        CHECK_THAT(maxPhase, Catch::Matchers::WithinAbs(
                                 static_cast<double>(2.0F * CollectibleField::kPhaseStep), 1e-5));
    }
}

TEST_CASE("CollectibleField::fill is idempotent and only ever fills beyond the frontier",
          "[game][collectibles][assets]") {
    const Library lib;
    std::array<PlacedChunk, 3> slots = threeSlots(lib);
    CollectibleField field = makeField(0);
    field.reset(3);
    field.fill(slots, lib.spawner.empty());
    const std::size_t once = field.liveCount();
    REQUIRE(once > 0);

    SECTION("calling again with the same slots adds nothing") {
        field.fill(slots, lib.spawner.empty());
        CHECK(field.liveCount() == once);
    }
    SECTION("a slot that moved farther down the track is filled; one that moved back is not") {
        slots[0] = slotEndingAt(lib.straight.prefab, -48.0F); // recycled to the front
        field.fill(slots, lib.spawner.empty());
        CHECK(field.liveCount() >= once); // new rows (may be zero if every segment rolled empty)
        const std::size_t afterFront = field.liveCount();
        slots[0] = slotEndingAt(lib.straight.prefab, 0.0F); // "behind" the frontier: ignored
        field.fill(slots, lib.spawner.empty());
        CHECK(field.liveCount() == afterFront);
    }
    SECTION("a slot without a prefab is skipped and does not move the frontier") {
        std::array<PlacedChunk, 1> empty{PlacedChunk{.zStart = -200.0F, .prefab = nullptr}};
        field.fill(empty, lib.spawner.empty());
        CHECK(field.liveCount() == once);
        std::array<PlacedChunk, 1> real{slotEndingAt(lib.straight.prefab, -60.0F)};
        field.fill(
            real,
            lib.spawner.empty()); // -72 > -200 would be "behind" if the empty slot had counted
        CHECK(field.liveCount() >= once);
    }
    SECTION("reset forgets the frontier") {
        field.reset(3);
        CHECK(field.liveCount() == 0);
        field.fill(slots, lib.spawner.empty());
        CHECK(field.liveCount() == once); // same seed, same slots, same rows
    }
}

TEST_CASE("CollectibleField: a seed replays the same rows, another seed differs",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib);

    const auto snapshot = [&](std::uint32_t seed) {
        CollectibleField field = makeField(0);
        field.reset(seed);
        field.fill(slots, lib.spawner.empty());
        std::vector<Collectible> out;
        for (const Collectible* c : liveItems(field)) {
            out.push_back(*c);
        }
        return out;
    };
    const std::vector<Collectible> a = snapshot(42);
    const std::vector<Collectible> b = snapshot(42);
    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(a[i].position == b[i].position);
        CHECK(a[i].kind == b[i].kind);
        CHECK(a[i].phase == b[i].phase);
    }

    // Over several seeds the layouts are not all identical.
    bool anyDifferent = false;
    for (std::uint32_t seed = 1; seed < 6 && !anyDifferent; ++seed) {
        const std::vector<Collectible> c = snapshot(seed);
        if (c.size() != a.size()) {
            anyDifferent = true;
            continue;
        }
        for (std::size_t i = 0; i < c.size(); ++i) {
            if (c[i].position != a[i].position || c[i].kind != a[i].kind) {
                anyDifferent = true;
            }
        }
    }
    CHECK(anyDifferent);
}

TEST_CASE("CollectibleField: kinds follow the weights, coins by far the most common",
          "[game][collectibles][assets]") {
    // Fill many fresh slots and count kinds per row (each row is kRowLength items of one kind).
    const Library lib;
    CollectibleField field = makeField(0);
    field.reset(11);
    std::array<int, kCollectibleKindCount> counts{};
    float zEnd = -12.0F;
    for (int i = 0; i < 400; ++i) {
        std::array<PlacedChunk, 1> one{slotEndingAt(lib.straight.prefab, zEnd)};
        field.fill(one, lib.spawner.empty());
        for (const Collectible* c : liveItems(field)) {
            ++counts[static_cast<std::size_t>(c->kind)];
        }
        field.tick(0.0F, zEnd - 100.0F); // the player is far past them: all retired
        REQUIRE(field.liveCount() == 0);
        zEnd -= ChunkPrefab::kLength;
    }
    const int total = counts[0] + counts[1] + counts[2] + counts[3];
    REQUIRE(total > 300);
    CHECK(counts[0] > total * 2 / 3); // coin: 40 of 50
    CHECK(counts[3] > 0);             // the emblem does appear...
    CHECK(counts[3] < total / 10);    // ...rarely
    CHECK(counts[0] > counts[1]);
    CHECK(counts[1] > counts[3]);
}

TEST_CASE("CollectibleField::collect takes an item once and scores its kind",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib);
    CollectibleField field = makeField(0);
    field.reset(1);
    field.fill(slots, lib.spawner.empty());
    const std::vector<const Collectible*> live = liveItems(field);
    REQUIRE_FALSE(live.empty());
    const Collectible target = *live.front();
    const std::size_t before = field.liveCount();

    SECTION("a box around the item collects it; the same box again collects nothing") {
        const int points = field.collect(boxAround(target.position));
        CHECK(points == kCollectibleValues[static_cast<std::size_t>(target.kind)]);
        CHECK(field.score() == points);
        CHECK(field.liveCount() == before - 1);
        CHECK(field.popCount() == 1);
        CHECK(field.collect(boxAround(target.position)) == 0);
        CHECK(field.score() == points);
        CHECK(field.popCount() == 1);
    }
    SECTION("the sphere is kRadius: a box 0.29 m away collects, 0.31 m away does not") {
        const math::Vec3 nearPos = target.position + math::Vec3(0.0F, 0.0F, 0.5F + 0.29F);
        const math::Vec3 farPos = target.position + math::Vec3(0.0F, 0.0F, 0.5F + 0.31F);
        CHECK(field.collect(boxAround(farPos)) == 0);
        CHECK(field.collect(boxAround(nearPos)) > 0);
    }
    SECTION("a box in another lane collects nothing") {
        const math::Vec3 other = target.position + math::Vec3(2.0F, 0.0F, 0.0F);
        const bool somethingThere = std::ranges::any_of(live, [&](const Collectible* c) {
            return c->position.x == other.x && std::fabs(c->position.z - other.z) < 0.8F;
        });
        const int points = field.collect(boxAround(other));
        CHECK((points == 0 || somethingThere));
    }
    SECTION("a box over a whole row takes the row in one call") {
        game::Aabb wide = boxAround(target.position);
        wide.min.z -= 3.0F;
        wide.max.z += 3.0F;
        const int points = field.collect(wide);
        CHECK(points >= kCollectibleValues[static_cast<std::size_t>(target.kind)] *
                            CollectibleField::kRowLength);
        CHECK(field.popCount() >= static_cast<std::size_t>(CollectibleField::kRowLength));
    }
}

TEST_CASE("CollectibleField::tick retires items behind the player and ages the pops",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib);
    CollectibleField field = makeField(0);
    field.reset(1);
    field.fill(slots, lib.spawner.empty());
    const std::size_t all = field.liveCount();
    REQUIRE(all > 0);

    SECTION("items stay while the player is ahead of them or within the recycle margin") {
        field.tick(1.0F / 60.0F, -10.0F); // the player has entered the first slot
        CHECK(field.liveCount() == all);
        float frontMostZ = -1000.0F; // the item nearest the start line
        for (const Collectible* c : liveItems(field)) {
            frontMostZ = std::max(frontMostZ, c->position.z);
        }
        // The player just short of kRecycleMargin past that item: everything is still live.
        field.tick(1.0F / 60.0F, frontMostZ - game::Track::kRecycleMargin + 0.01F);
        CHECK(field.liveCount() == all);
    }
    SECTION("once the player is kRecycleMargin past an item it is retired") {
        float frontMostZ = -1000.0F;
        for (const Collectible* c : liveItems(field)) {
            frontMostZ = std::max(frontMostZ, c->position.z);
        }
        field.tick(0.0F, frontMostZ - game::Track::kRecycleMargin - 0.01F);
        CHECK(field.liveCount() < all); // at least the nearest item is gone
        field.tick(0.0F, -100.0F);
        CHECK(field.liveCount() == 0);
    }
    SECTION("a pop lives kPopDuration and then frees its slot") {
        const Collectible target = *liveItems(field).front();
        REQUIRE(field.collect(boxAround(target.position)) > 0);
        REQUIRE(field.popCount() == 1);
        field.tick(CollectibleField::kPopDuration * 0.5F, -10.0F);
        CHECK(field.popCount() == 1);
        field.tick(CollectibleField::kPopDuration * 0.5F, -10.0F);
        CHECK(field.popCount() == 0);
    }
    SECTION("a pop is data: where the item was, its mesh, and a size that grows with its age") {
        // M4.19f: the field hands its pops out and the game submits them, as it does the items.
        // The field itself no longer sees the renderer.
        const Collectible target = *liveItems(field).front();
        CHECK(field.pops().empty());
        REQUIRE(field.collect(boxAround(target.position)) > 0);
        REQUIRE(field.pops().size() == 1);
        CHECK(field.pops().size() == field.popCount());

        const CollectibleField::Pop born = field.pops().front();
        CHECK(born.mesh == field.meshOf(target.kind));
        CHECK(born.age == 0.0F);
        CHECK(born.position.x == target.position.x); // the hover moves y alone
        CHECK(born.position.z == target.position.z);
        const math::Mat4 atBirth = CollectibleField::transformOf(born);
        for (int axis = 0; axis < 3; ++axis) {
            CHECK(atBirth.at(axis, axis) == 1.0F); // its own size at age 0
        }
        CHECK(atBirth.at(0, 3) == born.position.x);
        CHECK(atBirth.at(1, 3) == born.position.y);
        CHECK(atBirth.at(2, 3) == born.position.z);

        field.tick(CollectibleField::kPopDuration * 0.5F, -10.0F);
        REQUIRE(field.pops().size() == 1);
        const CollectibleField::Pop half = field.pops().front();
        CHECK(half.position == born.position); // it stays where the item was taken
        CHECK_THAT(half.age, Catch::Matchers::WithinAbs(
                                 static_cast<double>(CollectibleField::kPopDuration) * 0.5, 1e-6));
        const math::Mat4 halfway = CollectibleField::transformOf(half);
        const double expected =
            1.0 + (0.5 * (static_cast<double>(CollectibleField::kPopScale) - 1.0));
        for (int axis = 0; axis < 3; ++axis) {
            CHECK_THAT(halfway.at(axis, axis), Catch::Matchers::WithinAbs(expected, 1e-5));
        }
        CHECK(halfway.at(2, 3) == born.position.z);

        // The size is clamped at both ends of a pop's life.
        const CollectibleField::Pop old{.position = born.position, .mesh = born.mesh, .age = 9.0F};
        CHECK(CollectibleField::transformOf(old).at(0, 0) == CollectibleField::kPopScale);
        const CollectibleField::Pop unborn{
            .position = born.position, .mesh = born.mesh, .age = -1.0F};
        CHECK(CollectibleField::transformOf(unborn).at(1, 1) == 1.0F);
    }
    SECTION("the clock wraps at 2 pi seconds and the items keep their rest positions") {
        const Collectible target = *liveItems(field).front();
        for (int i = 0; i < 600; ++i) {
            field.tick(1.0F / 60.0F, -10.0F); // ten seconds
        }
        const Collectible* same = nullptr;
        for (const Collectible* c : liveItems(field)) {
            if (c->position == target.position) {
                same = c;
            }
        }
        REQUIRE(same != nullptr);
        CHECK(same->phase == target.phase);
    }
}

TEST_CASE("CollectibleField: more than kMaxPops pickups at once keeps the newest",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib);
    CollectibleField field = makeField(0);
    field.reset(1);
    field.fill(slots, lib.spawner.empty());
    REQUIRE(field.liveCount() > CollectibleField::kMaxPops);

    // One enormous box: every live item is taken in one call.
    const game::Aabb everything{.min = math::Vec3(-10.0F, -10.0F, -100.0F),
                                .max = math::Vec3(10.0F, 10.0F, 10.0F)};
    const int points = field.collect(everything);
    CHECK(points > 0);
    CHECK(field.liveCount() == 0);
    CHECK(field.popCount() == CollectibleField::kMaxPops); // capped, never past the array
    field.tick(CollectibleField::kPopDuration, -10.0F);
    CHECK(field.popCount() == 0);
    // The RNG that follows the pop array in memory still works: a refill lays rows again.
    field.reset(1);
    field.fill(slots, lib.spawner.empty());
    CHECK(field.liveCount() > 0);
}

TEST_CASE("CollectibleField::transformOf spins about y and hovers around the rest position",
          "[game][collectibles][assets]") {
    CollectibleField field = makeField(0);
    field.reset(1);
    const game::KitAsset crate{.name = "crate",
                               .file = "x",
                               .triangles = 1,
                               .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                               .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                               .collider = game::ColliderKind::Box,
                               .light = std::nullopt};
    ChunkPrefab prefab{.name = "flat", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back({.assetName = "crate",
                                 .position = math::Vec3(20.0F, 0.0F, -6.0F), // far off the lanes
                                 .kitAsset = &crate});
    std::array<PlacedChunk, 1> one{slotEndingAt(prefab, -12.0F)};
    const Spawner spawner;
    field.fill(one, spawner.empty());
    const std::vector<const Collectible*> live = liveItems(field);
    REQUIRE_FALSE(live.empty());

    SECTION("at clock 0 an item with phase 0 sits exactly at its rest position, unrotated") {
        const Collectible* first = nullptr;
        for (const Collectible* c : live) {
            if (c->phase == 0.0F) {
                first = c;
            }
        }
        REQUIRE(first != nullptr);
        const math::Mat4 m = field.transformOf(*first);
        CHECK(math::transformPoint(m, math::Vec3(0.0F, 0.0F, 0.0F)) == first->position);
        CHECK(m.at(0, 0) == 1.0F);
        CHECK(m.at(2, 2) == 1.0F);
    }
    SECTION("the hover is bounded by kHoverAmplitude and the spin is a pure y rotation") {
        const Collectible& c = *live.front();
        float lowest = 1e9F;
        float highest = -1e9F;
        for (int i = 0; i < 240; ++i) {
            field.tick(1.0F / 60.0F, -5.0F);
            const math::Mat4 m = field.transformOf(c);
            const math::Vec3 at = math::transformPoint(m, math::Vec3(0.0F, 0.0F, 0.0F));
            CHECK(at.x == c.position.x);
            CHECK(at.z == c.position.z);
            lowest = std::min(lowest, at.y);
            highest = std::max(highest, at.y);
            const math::Vec3 up = math::transformDirection(m, math::Vec3(0.0F, 1.0F, 0.0F));
            CHECK_THAT(up.y, Catch::Matchers::WithinAbs(1.0, 1e-6));
        }
        CHECK_THAT(highest - c.position.y,
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(CollectibleField::kHoverAmplitude), 2e-3));
        CHECK_THAT(c.position.y - lowest,
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(CollectibleField::kHoverAmplitude), 2e-3));
    }
    SECTION("after a quarter second the spin is kSpinRate / 4 radians") {
        const Collectible* first = nullptr;
        for (const Collectible* c : live) {
            if (c->phase == 0.0F) {
                first = c;
            }
        }
        REQUIRE(first != nullptr);
        field.tick(0.25F, -5.0F);
        const math::Mat4 m = field.transformOf(*first);
        const math::Vec3 fwd = math::transformDirection(m, math::Vec3(0.0F, 0.0F, 1.0F));
        const float angle = std::atan2(fwd.x, fwd.z);
        CHECK_THAT(std::fabs(angle),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(CollectibleField::kSpinRate) / 4.0, 1e-4));
    }
}

TEST_CASE("CollectibleField: a long walk never overflows the pool and keeps spawning",
          "[game][collectibles][assets]") {
    // Nine slots cycling like the Track does: the one behind the player moves to the front and
    // takes the next prefab; the player advances 12 m per step. Two thousand steps = 24 km.
    const Library lib;
    const std::array<const ChunkPrefab*, 3> prefabs{&lib.straight.prefab, &lib.corridor.prefab,
                                                    &lib.stairs.prefab};
    std::array<PlacedChunk, game::Track::kChunkCount> slots{};
    for (std::size_t i = 0; i < slots.size(); ++i) {
        slots[i] = PlacedChunk{.zStart = -static_cast<float>(i + 1) * ChunkPrefab::kLength,
                               .prefab = prefabs[i % 3]};
    }
    CollectibleField field = makeField(0);
    field.reset(5);
    field.fill(slots, lib.spawner.empty());

    std::size_t head = 0;
    float playerZ = 0.0F;
    std::size_t maxLive = 0;
    std::size_t spawnedSteps = 0;
    const std::size_t before = g_allocations;
    for (int step = 0; step < 2000; ++step) {
        playerZ -= ChunkPrefab::kLength;
        // Recycle the slot now kRecycleMargin behind the player to the front.
        float front = 0.0F;
        for (const PlacedChunk& s : slots) {
            front = std::min(front, s.zStart);
        }
        slots[head].zStart = front - ChunkPrefab::kLength;
        slots[head].prefab = prefabs[static_cast<std::size_t>(step) % 3];
        head = (head + 1) % slots.size();
        const std::size_t liveBefore = field.liveCount();
        field.fill(slots, lib.spawner.empty());
        if (field.liveCount() > liveBefore) {
            ++spawnedSteps;
        }
        field.tick(1.5F, playerZ);
        (void)field.collect(boxAround(math::Vec3(0.0F, 1.0F, playerZ)));
        maxLive = std::max(maxLive, field.liveCount());
        REQUIRE(field.liveCount() <= CollectibleField::kPoolSize);
    }
    CHECK(g_allocations == before);
    CHECK(maxLive > 0);
    CHECK(maxLive < CollectibleField::kPoolSize); // the pool has headroom at this density
    CHECK(spawnedSteps > 1000);                   // rows keep coming for the whole walk
    CHECK(field.score() > 0);
}

// ------------------------------------------------------------------ M4.5: origin rebase
namespace {

// Live items nearest the start line first, row mates by x: the same order in both twins.
std::vector<const Collectible*> orderedItems(const CollectibleField& field) {
    std::vector<const Collectible*> out = liveItems(field);
    std::ranges::sort(out, [](const Collectible* a, const Collectible* b) {
        return a->position.z != b->position.z ? a->position.z > b->position.z
                                              : a->position.x < b->position.x;
    });
    return out;
}

// The first way `moved` is not `plain` shifted by `shift` along z, or "" when it is.
std::string shiftedDifference(const CollectibleField& plain, const CollectibleField& moved,
                              float shift) {
    const std::vector<const Collectible*> a = orderedItems(plain);
    const std::vector<const Collectible*> b = orderedItems(moved);
    if (a.size() != b.size()) {
        return "live " + std::to_string(a.size()) + " against " + std::to_string(b.size());
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        const Collectible& p = *a[i];
        const Collectible& m = *b[i];
        if (m.position.z != p.position.z + shift || m.position.x != p.position.x ||
            m.position.y != p.position.y || m.kind != p.kind || m.phase != p.phase) {
            return "item " + std::to_string(i) + " at z " + std::to_string(p.position.z) + ": " +
                   std::to_string(m.position.z);
        }
    }
    if (plain.score() != moved.score() || plain.popCount() != moved.popCount()) {
        return "score or pops";
    }
    return "";
}

} // namespace

TEST_CASE("CollectibleField::rebaseOrigin: a rebased field is the unmoved one, shifted",
          "[game][collectibles][assets][rebase]") {
    constexpr float kShift = 40.0F * ChunkPrefab::kLength;
    const Library lib;
    const std::array<const ChunkPrefab*, 3> prefabs{&lib.straight.prefab, &lib.corridor.prefab,
                                                    &lib.stairs.prefab};
    std::array<PlacedChunk, game::Track::kChunkCount> plainSlots{};
    for (std::size_t i = 0; i < plainSlots.size(); ++i) {
        plainSlots[i] = PlacedChunk{.zStart = -static_cast<float>(i + 1) * ChunkPrefab::kLength,
                                    .prefab = prefabs[i % 3]};
    }
    std::array<PlacedChunk, game::Track::kChunkCount> movedSlots = plainSlots;
    CollectibleField plain = makeField(0);
    CollectibleField moved = makeField(0);
    plain.reset(5);
    moved.reset(5);
    plain.fill(plainSlots, lib.spawner.empty());
    moved.fill(movedSlots, lib.spawner.empty());
    REQUIRE(plain.liveCount() > 0);

    SECTION("one rebase moves every item; a second fill adds nothing") {
        const std::size_t before = g_allocations;
        moved.rebaseOrigin(kShift);
        CHECK(g_allocations == before);
        for (PlacedChunk& s : movedSlots) {
            s.zStart += kShift;
        }
        CHECK(shiftedDifference(plain, moved, kShift).empty());

        // The frontier moved with the slots: the rows already laid are not laid again.
        moved.fill(movedSlots, lib.spawner.empty());
        CHECK(moved.liveCount() == plain.liveCount());
        CHECK(shiftedDifference(plain, moved, kShift).empty());
    }
    SECTION("an item is collected where it now is, not where it was") {
        const math::Vec3 at = orderedItems(plain).front()->position;
        moved.rebaseOrigin(kShift);
        CHECK(moved.collect(boxAround(at)) == 0);
        const int points = moved.collect(boxAround(at + math::Vec3(0.0F, 0.0F, kShift)));
        CHECK(points > 0);
        CHECK(points == plain.collect(boxAround(at)));
        CHECK(shiftedDifference(plain, moved, kShift).empty());
    }
    SECTION("a 2.4 km walk with a rebase every 480 m lays, retires and scores the same") {
        std::size_t head = 0;
        float playerZ = 0.0F;
        float shift = 0.0F;
        int rebases = 0;
        std::size_t spawned = 0;
        for (int step = 0; step < 200; ++step) {
            playerZ -= ChunkPrefab::kLength;
            float front = 0.0F;
            for (const PlacedChunk& s : plainSlots) {
                front = std::min(front, s.zStart);
            }
            plainSlots[head].zStart = front - ChunkPrefab::kLength;
            plainSlots[head].prefab = prefabs[static_cast<std::size_t>(step) % 3];
            movedSlots[head].zStart = plainSlots[head].zStart + shift;
            movedSlots[head].prefab = plainSlots[head].prefab;
            head = (head + 1) % plainSlots.size();

            const std::size_t liveBefore = plain.liveCount();
            plain.fill(plainSlots, lib.spawner.empty());
            moved.fill(movedSlots, lib.spawner.empty());
            spawned += plain.liveCount() - liveBefore;
            (void)plain.collect(boxAround(math::Vec3(0.0F, 1.0F, playerZ)));
            (void)moved.collect(boxAround(math::Vec3(0.0F, 1.0F, playerZ + shift)));
            plain.tick(0.05F, playerZ);
            moved.tick(0.05F, playerZ + shift);

            if (-(playerZ + shift) >= kShift) { // what Game::rebaseIfFar asks
                moved.rebaseOrigin(kShift);
                for (PlacedChunk& s : movedSlots) {
                    s.zStart += kShift;
                }
                shift += kShift;
                ++rebases;
            }
            const std::string difference = shiftedDifference(plain, moved, shift);
            INFO("step " << step << ", shift " << shift << ": " << difference);
            REQUIRE(difference.empty());
        }
        CHECK(rebases == 5);
        CHECK(spawned > 100);
        CHECK(plain.score() > 0);
    }
}
