// M3.5: collectibles - lane occupancy from a slot's box colliders (the spawner's "where is it
// safe to put a row"), then the pooled pickups, the rows, the score and the pops. Pure logic:
// the real chunk files are resolved against the loaded Kit by hand, no GL.

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/chunk.hpp"
#include "game/collectibles.hpp"
#include "game/collision.hpp"
#include "game/kit.hpp"
#include "game/track.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using game::ChunkPrefab;
using game::Kit;
using game::LaneOccupancy;
using game::PlacedChunk;

namespace {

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

// The kit and one chunk file, with every placement's kitAsset pointed into the kit the way
// ChunkLibrary::resolveAssets does it (without the mesh registry: occupancy needs no meshes).
struct LoadedChunk {
    Kit kit;
    ChunkPrefab prefab;
};

LoadedChunk loadResolved(std::string_view chunkName) {
    LoadedChunk out;
    const fs::path root = platform::fs::assetRoot();
    CaptureStderr capture;
    REQUIRE(out.kit.load(root / "kit.txt"));
    game::ChunkParseResult parsed =
        game::loadChunk(root / "chunks" / (std::string(chunkName) + ".chunk"));
    INFO(parsed.error);
    REQUIRE(parsed.prefab.has_value());
    out.prefab = std::move(parsed.prefab).value_or(ChunkPrefab{});
    for (game::Placement& p : out.prefab.placements) {
        p.kitAsset = out.kit.find(p.assetName);
        REQUIRE(p.kitAsset != nullptr);
    }
    return out;
}

// A slot whose entry edge is at `zEnd` (world), so chunk-local z = world z - zEnd.
PlacedChunk slotEndingAt(const ChunkPrefab& prefab, float zEnd, float baseY = 0.0F) {
    return PlacedChunk{.zStart = zEnd - ChunkPrefab::kLength, .baseY = baseY, .prefab = &prefab};
}

} // namespace

// ------------------------------------------------------------------ LaneOccupancy
TEST_CASE("LaneOccupancy: an empty slot blocks nothing", "[game][collectibles]") {
    const PlacedChunk empty{.zStart = -24.0F, .prefab = nullptr};
    const LaneOccupancy occ = LaneOccupancy::of(empty);
    for (const int lane : {-1, 0, 1}) {
        CHECK(occ.freeLane(lane));
        CHECK_FALSE(occ.blocked(lane, -24.0F, -12.0F));
    }
}

TEST_CASE("LaneOccupancy: lanes outside -1..1 are never free", "[game][collectibles]") {
    const PlacedChunk empty{.zStart = -24.0F, .prefab = nullptr};
    const LaneOccupancy occ = LaneOccupancy::of(empty);
    CHECK_FALSE(occ.freeLane(2));
    CHECK_FALSE(occ.freeLane(-2));
    CHECK(occ.blocked(2, -24.0F, -12.0F));
    CHECK(occ.blocked(-5, -24.0F, -12.0F));
}

TEST_CASE("LaneOccupancy: straight has every lane free except one box and one barrier",
          "[game][collectibles][assets]") {
    // straight: a 0.6 m box in lane -1 at local z -5 (metres 4.69..5.31 from the entry) and a
    // barrier across lane +1 at local z -9 (8.7..9.3). Pillars, lockers, plants and the sign all
    // stand outside x = +-2.45. The slot sits at world [-36, -24): entry edge -24.
    const LoadedChunk loaded = loadResolved("straight");
    const PlacedChunk slot = slotEndingAt(loaded.prefab, -24.0F);
    const LaneOccupancy occ = LaneOccupancy::of(slot);

    CHECK(occ.freeLane(0)); // the centre lane runs clean through
    CHECK_FALSE(occ.freeLane(-1));
    CHECK_FALSE(occ.freeLane(1));

    SECTION("blocked answers in world z, [zFar, zNear)") {
        CHECK(occ.blocked(-1, -29.5F, -28.5F));       // the box
        CHECK_FALSE(occ.blocked(-1, -28.0F, -24.0F)); // before it
        CHECK_FALSE(occ.blocked(-1, -36.0F, -30.0F)); // after it
        CHECK(occ.blocked(1, -33.5F, -32.5F));        // the barrier
        CHECK_FALSE(occ.blocked(1, -32.0F, -24.0F));  // before it
        CHECK_FALSE(occ.blocked(0, -36.0F, -24.0F));  // lane 0, the whole slot
        CHECK(occ.blocked(-1, -36.0F, -24.0F));       // whole slot queries see the box
    }
    SECTION("metre cells: a box that straddles a metre line marks both cells") {
        // The box covers 4.69..5.31 m from the entry: cells 4 and 5, and nothing else.
        CHECK(occ.blocked(-1, -28.9F, -28.1F));       // inside cell 4 (28..29)
        CHECK(occ.blocked(-1, -29.9F, -29.1F));       // inside cell 5 (29..30)
        CHECK_FALSE(occ.blocked(-1, -27.9F, -27.1F)); // cell 3
        CHECK_FALSE(occ.blocked(-1, -30.9F, -30.1F)); // cell 6
    }
    SECTION("an empty or inverted range is not blocked") {
        CHECK_FALSE(occ.blocked(-1, -29.0F, -29.0F));
    }
    SECTION("ranges outside the slot are clamped, not wrapped") {
        CHECK_FALSE(occ.blocked(-1, -24.0F, -12.0F)); // the slot in front: nothing known
        CHECK_FALSE(occ.blocked(-1, -48.0F, -36.0F)); // the slot behind
        CHECK(occ.blocked(-1, -48.0F, -12.0F));       // a range that covers this slot
    }
}

TEST_CASE("LaneOccupancy: narrow_corridor, the dodge-and-jump chunk",
          "[game][collectibles][assets]") {
    // Box stack in lane 0 at 3.04..3.96 m, a 0.6 m box in lane +1 at 3.19..3.81, the low bar
    // across lanes -1 and 0 at 7.85..8.15, a box in lane -1 at 10.69..11.31. Pillars, sign and
    // plant are outside the lanes. Entry edge at -24.
    const LoadedChunk loaded = loadResolved("narrow_corridor");
    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(loaded.prefab, -24.0F));

    CHECK_FALSE(occ.freeLane(-1));
    CHECK_FALSE(occ.freeLane(0));
    CHECK_FALSE(occ.freeLane(1));

    // The first four metres: lanes 0 and +1 blocked by the stack and the box, lane -1 open.
    CHECK(occ.blocked(0, -28.0F, -24.0F));
    CHECK(occ.blocked(1, -28.0F, -24.0F));
    CHECK_FALSE(occ.blocked(-1, -28.0F, -24.0F));
    // Metres 4 to 7: everything open (the sign stands at x = 2.95..3.85).
    for (const int lane : {-1, 0, 1}) {
        INFO(lane);
        CHECK_FALSE(occ.blocked(lane, -31.0F, -28.0F));
    }
    // The low bar: two lanes at once, metres 7 and 8; lane +1 stays open there.
    CHECK(occ.blocked(-1, -32.5F, -31.5F));
    CHECK(occ.blocked(0, -32.5F, -31.5F));
    CHECK_FALSE(occ.blocked(1, -33.0F, -31.0F));
    // The last box, lane -1 only.
    CHECK(occ.blocked(-1, -35.5F, -34.5F));
    CHECK_FALSE(occ.blocked(0, -36.0F, -33.0F));
    CHECK_FALSE(occ.blocked(1, -36.0F, -33.0F));
}

TEST_CASE("LaneOccupancy: stairs, the barrier stands on the upper floor and still counts",
          "[game][collectibles][assets]") {
    // The barrier sits at local y = 1 on the raised floor past the ramp (8.7..9.3 m from the
    // entry), so the height filter must compare against the floor there, not y = 0. The six
    // railings at x = +-3.2 and the plants and pillars further out touch no lane.
    const LoadedChunk loaded = loadResolved("stairs");
    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(loaded.prefab, -24.0F));

    CHECK(occ.freeLane(-1));
    CHECK(occ.freeLane(1));
    CHECK_FALSE(occ.freeLane(0));
    CHECK(occ.blocked(0, -33.5F, -32.5F));
    CHECK_FALSE(occ.blocked(0, -32.0F, -24.0F)); // the flat part and the ramp are clear
    CHECK_FALSE(occ.blocked(0, -36.0F, -34.0F)); // and the upper floor past the barrier

    SECTION("a raised slot gives the same answer: baseY shifts boxes and floor together") {
        const LaneOccupancy raised = LaneOccupancy::of(slotEndingAt(loaded.prefab, -60.0F, 2.0F));
        CHECK(raised.freeLane(-1));
        CHECK_FALSE(raised.freeLane(0));
        CHECK(raised.blocked(0, -69.5F, -68.5F));
        CHECK_FALSE(raised.blocked(0, -68.0F, -60.0F));
    }
}

TEST_CASE("LaneOccupancy: things above the head or on the floor do not block",
          "[game][collectibles]") {
    // Hand-built prefab: one box asset placed as a lintel at y = 2 (bottom above the 1.7 m
    // player), one as a slab whose top is at y = 0.04, one proper obstacle.
    const game::KitAsset lintel{.name = "lintel",
                                .file = "x",
                                .triangles = 1,
                                .boundsMin = math::Vec3(-3.0F, 0.0F, -0.2F),
                                .boundsMax = math::Vec3(3.0F, 0.5F, 0.2F),
                                .collider = game::ColliderKind::Box};
    const game::KitAsset slab{.name = "slab",
                              .file = "x",
                              .triangles = 1,
                              .boundsMin = math::Vec3(-3.0F, 0.0F, -0.5F),
                              .boundsMax = math::Vec3(3.0F, 0.04F, 0.5F),
                              .collider = game::ColliderKind::Box};
    const game::KitAsset crate{.name = "crate",
                               .file = "x",
                               .triangles = 1,
                               .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                               .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                               .collider = game::ColliderKind::Box};
    ChunkPrefab prefab{.name = "hand", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back({.assetName = "lintel",
                                 .position = math::Vec3(0.0F, 2.0F, -2.0F),
                                 .kitAsset = &lintel,
                                 .meshId = std::nullopt});
    prefab.placements.push_back({.assetName = "slab",
                                 .position = math::Vec3(0.0F, 0.0F, -5.0F),
                                 .kitAsset = &slab,
                                 .meshId = std::nullopt});
    prefab.placements.push_back({.assetName = "crate",
                                 .position = math::Vec3(2.0F, 0.0F, -9.0F),
                                 .kitAsset = &crate,
                                 .meshId = std::nullopt});
    prefab.placements.push_back({.assetName = "unresolved",
                                 .position = math::Vec3(-2.0F, 0.0F, -9.0F),
                                 .kitAsset = nullptr,
                                 .meshId = std::nullopt}); // skipped, never dereferenced

    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, 0.0F));
    CHECK(occ.freeLane(-1));
    CHECK(occ.freeLane(0));
    CHECK_FALSE(occ.freeLane(1));
    CHECK(occ.blocked(1, -9.5F, -8.5F));
}

TEST_CASE("LaneOccupancy: a box poking past the slot's edges is clamped to it",
          "[game][collectibles]") {
    const game::KitAsset crate{.name = "crate",
                               .file = "x",
                               .triangles = 1,
                               .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                               .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                               .collider = game::ColliderKind::Box};
    ChunkPrefab prefab{.name = "edges", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back({.assetName = "crate",
                                 .position = math::Vec3(0.0F, 0.0F, 0.0F),
                                 .kitAsset = &crate,
                                 .meshId = std::nullopt});
    prefab.placements.push_back({.assetName = "crate",
                                 .position = math::Vec3(-2.0F, 0.0F, -12.0F),
                                 .kitAsset = &crate,
                                 .meshId = std::nullopt});

    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, -12.0F));
    CHECK(occ.blocked(0, -13.0F, -12.0F)); // the entry metre
    CHECK_FALSE(occ.blocked(0, -24.0F, -13.0F));
    CHECK(occ.blocked(-1, -24.0F, -23.0F)); // the far metre
    CHECK_FALSE(occ.blocked(-1, -23.0F, -12.0F));
}

TEST_CASE("LaneOccupancy::of never allocates", "[game][collectibles][assets]") {
    const LoadedChunk loaded = loadResolved("narrow_corridor");
    const PlacedChunk slot = slotEndingAt(loaded.prefab, -24.0F);
    const std::size_t before = g_allocations;
    for (int i = 0; i < 100; ++i) {
        const LaneOccupancy occ = LaneOccupancy::of(slot);
        CHECK_FALSE(occ.freeLane(0));
    }
    CHECK(g_allocations == before);
}

// ------------------------------------------------------------------ CollectibleField
namespace {

using game::Collectible;
using game::CollectibleField;
using game::CollectibleKind;
using game::kCollectibleKindCount;
using game::kCollectibleValues;

// Mesh ids are opaque to the field; any four distinct values do.
constexpr std::array<game::MeshId, kCollectibleKindCount> kMeshes{
    game::MeshId{10}, game::MeshId{11}, game::MeshId{12}, game::MeshId{13}};

// Three real prefabs, kept alive for the slots that point at them.
struct Library {
    LoadedChunk straight = loadResolved("straight");
    LoadedChunk corridor = loadResolved("narrow_corridor");
    LoadedChunk stairs = loadResolved("stairs");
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

TEST_CASE("CollectibleField::reset leaves an empty field with score 0", "[game][collectibles]") {
    CollectibleField field(kMeshes, 0);
    field.reset(7);
    CHECK(field.score() == 0);
    CHECK(field.liveCount() == 0);
    CHECK(field.popCount() == 0);
    CHECK(field.items().size() == CollectibleField::kPoolSize);
    CHECK(field.meshOf(CollectibleKind::Coin) == kMeshes[0]);
    CHECK(field.meshOf(CollectibleKind::Emblem) == kMeshes[3]);
}

TEST_CASE("CollectibleField::fill lays rows only where the lane is clear, on the floor",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib, 2.0F);
    CollectibleField field(kMeshes, 0);
    field.reset(1);
    field.fill(slots);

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
        // Never inside an obstacle's lane cell, with the pickup's own half metre of clearance.
        const int lane = static_cast<int>(c->position.x / 2.0F);
        CHECK_FALSE(
            LaneOccupancy::of(*slot).blocked(lane, c->position.z - 0.5F, c->position.z + 0.5F));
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
    CollectibleField field(kMeshes, 0);
    field.reset(3);
    field.fill(slots);
    const std::size_t once = field.liveCount();
    REQUIRE(once > 0);

    SECTION("calling again with the same slots adds nothing") {
        field.fill(slots);
        CHECK(field.liveCount() == once);
    }
    SECTION("a slot that moved farther down the track is filled; one that moved back is not") {
        slots[0] = slotEndingAt(lib.straight.prefab, -48.0F); // recycled to the front
        field.fill(slots);
        CHECK(field.liveCount() >= once); // new rows (may be zero if every segment rolled empty)
        const std::size_t afterFront = field.liveCount();
        slots[0] = slotEndingAt(lib.straight.prefab, 0.0F); // "behind" the frontier: ignored
        field.fill(slots);
        CHECK(field.liveCount() == afterFront);
    }
    SECTION("a slot without a prefab is skipped and does not move the frontier") {
        std::array<PlacedChunk, 1> empty{PlacedChunk{.zStart = -200.0F, .prefab = nullptr}};
        field.fill(empty);
        CHECK(field.liveCount() == once);
        std::array<PlacedChunk, 1> real{slotEndingAt(lib.straight.prefab, -60.0F)};
        field.fill(real); // -72 > -200 would be "behind" if the empty slot had counted
        CHECK(field.liveCount() >= once);
    }
    SECTION("reset forgets the frontier") {
        field.reset(3);
        CHECK(field.liveCount() == 0);
        field.fill(slots);
        CHECK(field.liveCount() == once); // same seed, same slots, same rows
    }
}

TEST_CASE("CollectibleField: a seed replays the same rows, another seed differs",
          "[game][collectibles][assets]") {
    const Library lib;
    const std::array<PlacedChunk, 3> slots = threeSlots(lib);

    const auto snapshot = [&](std::uint32_t seed) {
        CollectibleField field(kMeshes, 0);
        field.reset(seed);
        field.fill(slots);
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
    CollectibleField field(kMeshes, 0);
    field.reset(11);
    std::array<int, kCollectibleKindCount> counts{};
    float zEnd = -12.0F;
    for (int i = 0; i < 400; ++i) {
        std::array<PlacedChunk, 1> one{slotEndingAt(lib.straight.prefab, zEnd)};
        field.fill(one);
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
    CollectibleField field(kMeshes, 0);
    field.reset(1);
    field.fill(slots);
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
    CollectibleField field(kMeshes, 0);
    field.reset(1);
    field.fill(slots);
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
    CollectibleField field(kMeshes, 0);
    field.reset(1);
    field.fill(slots);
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
    field.fill(slots);
    CHECK(field.liveCount() > 0);
}

TEST_CASE("CollectibleField::transformOf spins about y and hovers around the rest position",
          "[game][collectibles]") {
    CollectibleField field(kMeshes, 0);
    field.reset(1);
    const game::KitAsset crate{.name = "crate",
                               .file = "x",
                               .triangles = 1,
                               .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                               .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                               .collider = game::ColliderKind::Box};
    ChunkPrefab prefab{.name = "flat", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back({.assetName = "crate",
                                 .position = math::Vec3(20.0F, 0.0F, -6.0F), // far off the lanes
                                 .kitAsset = &crate,
                                 .meshId = std::nullopt});
    std::array<PlacedChunk, 1> one{slotEndingAt(prefab, -12.0F)};
    field.fill(one);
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
    CollectibleField field(kMeshes, 0);
    field.reset(5);
    field.fill(slots);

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
        field.fill(slots);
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
