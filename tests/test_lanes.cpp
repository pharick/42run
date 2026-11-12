// M3.6: the lanes - the track's lane constants (game/lanes.hpp) and the lane grid
// (game/lane_occupancy.hpp), a slot as 3 lanes x 12 metres of CellKind. The spawners write it with
// mark() and read it with at(); of() rasterises a prefab's own box colliders, in chunk-local
// space, and is the validator behind the kit invariant "a chunk never blocks a lane" (allFree);
// the box it gives a placement (scaled about the pivot, turned about y, moved to its position) is
// covered through it. Pure logic: chunk files are resolved against the loaded Kit by hand, no GL.

#include "engine/math/vec.hpp"
#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/lanes.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/fixtures.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;
using game::CellKind;
using game::ChunkPrefab;
using game::Kit;
using game::LaneOccupancy;

namespace {

// The kit and one cube fixture from tests/fixtures/chunks/, with every placement's kitAsset
// pointed into the kit the way ChunkLibrary::resolveAssets does it (no meshes: the grid needs
// none).
struct LoadedChunk {
    Kit kit;
    ChunkPrefab prefab;
};

LoadedChunk loadFixture(std::string_view chunkName) {
    LoadedChunk out;
    const fs::path root = platform::fs::assetRoot();
    CaptureStderr capture;
    REQUIRE(out.kit.load(root / "kit.txt"));
    std::optional<ChunkPrefab> parsed = game::loadChunk(fixtures::chunk(chunkName));
    INFO(capture.str());
    REQUIRE(parsed.has_value());
    out.prefab = std::move(parsed).value_or(ChunkPrefab{});
    for (game::Placement& p : out.prefab.placements) {
        p.kitAsset = out.kit.find(p.assetName);
        REQUIRE(p.kitAsset != nullptr);
    }
    return out;
}

// A unit crate asset for hand-built prefabs: 1 x 1 x 1 m, pivot at the bottom centre.
const game::KitAsset& crateAsset() {
    static const game::KitAsset crate{.name = "crate",
                                      .file = "x",
                                      .triangles = 1,
                                      .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                                      .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                                      .collider = game::ColliderKind::Box,
                                      .light = std::nullopt};
    return crate;
}

// A deliberately asymmetric asset: 2 m along +x, 1 m up, 1 m along +z, pivot at its corner, so
// every quarter turn about y gives a different footprint.
const game::KitAsset& cornerAsset() {
    static const game::KitAsset corner{.name = "corner",
                                       .file = "x",
                                       .triangles = 1,
                                       .boundsMin = math::Vec3(0.0F, 0.0F, 0.0F),
                                       .boundsMax = math::Vec3(2.0F, 1.0F, 1.0F),
                                       .collider = game::ColliderKind::Box,
                                       .light = std::nullopt};
    return corner;
}

game::Placement place(const game::KitAsset& asset, math::Vec3 at, float scale = 1.0F,
                      float rotY = 0.0F) {
    return {
        .assetName = asset.name, .position = at, .rotY = rotY, .scale = scale, .kitAsset = &asset};
}

// Every cell of `occ` that is not Free, as "lane:metre" for a readable failure.
std::string nonFreeCells(const LaneOccupancy& occ) {
    std::string out;
    for (int lane = -1; lane <= 1; ++lane) {
        for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
            if (occ.at(lane, m) != CellKind::Free) {
                out += std::to_string(lane) + ":" + std::to_string(m) + " ";
            }
        }
    }
    return out;
}

} // namespace

// ------------------------------------------------------------------ the grid itself
TEST_CASE("Lanes: three of them, 2 m apart, centred on x = 0", "[game][lanes]") {
    // The assets are authored against these (assets/README.md): lanes at x = -2 / 0 / +2.
    STATIC_CHECK(game::kMinLane == -1);
    STATIC_CHECK(game::kMaxLane == 1);
    STATIC_CHECK(game::kLaneCount == 3);
    STATIC_CHECK(game::kLaneWidth == 2.0F);
    STATIC_CHECK(game::laneX(-1) == -2.0F);
    STATIC_CHECK(game::laneX(0) == 0.0F);
    STATIC_CHECK(game::laneX(1) == 2.0F);

    SECTION("isLane is true for exactly the lanes between kMinLane and kMaxLane") {
        for (int lane = -5; lane <= 5; ++lane) {
            INFO("lane " << lane);
            CHECK(game::isLane(lane) == (lane >= game::kMinLane && lane <= game::kMaxLane));
        }
    }
    SECTION("laneIndex numbers the lanes 0, 1, 2 from the left: a row of a per-lane array") {
        STATIC_CHECK(game::laneIndex(game::kMinLane) == 0);
        STATIC_CHECK(game::laneIndex(0) == 1);
        STATIC_CHECK(game::laneIndex(game::kMaxLane) == 2);
        STATIC_CHECK(game::laneIndex(game::kMaxLane) + 1 ==
                     static_cast<std::size_t>(game::kLaneCount));
    }
}

TEST_CASE("LaneOccupancy: geometry of the grid", "[game][lanes]") {
    STATIC_CHECK(LaneOccupancy::kMeters == 12);
    STATIC_CHECK(static_cast<float>(LaneOccupancy::kMeters) == ChunkPrefab::kLength);
    // Weakest first (M3.12): mark() keeps the stronger of two kinds by this order.
    STATIC_CHECK(CellKind::Free < CellKind::Hop);
    STATIC_CHECK(CellKind::Hop < CellKind::Hurdle);
    STATIC_CHECK(CellKind::Hurdle < CellKind::Dodge);

    const LaneOccupancy occ(-24.0F);
    CHECK(occ.zEnd() == -24.0F);
    CHECK(occ.zOfCell(0) == -24.5F);  // the first metre's centre, just inside the entry edge
    CHECK(occ.zOfCell(11) == -35.5F); // the last, just inside the far edge
    CHECK(occ.allFree());

    const LaneOccupancy empty;
    CHECK(empty.zEnd() == 0.0F);
    CHECK(empty.allFree());
}

TEST_CASE("LaneOccupancy::mark and at: strength order, range safety", "[game][lanes]") {
    LaneOccupancy occ(-12.0F);

    SECTION("a fresh cell takes any kind") {
        occ.mark(0, 3, CellKind::Hurdle);
        CHECK(occ.at(0, 3) == CellKind::Hurdle);
        CHECK_FALSE(occ.allFree());
        occ.mark(-1, 3, CellKind::Hop);
        CHECK(occ.at(-1, 3) == CellKind::Hop);
        occ.mark(1, 3, CellKind::Dodge);
        CHECK(occ.at(1, 3) == CellKind::Dodge);
        CHECK(occ.at(-1, 4) == CellKind::Free); // neighbours untouched
        CHECK(occ.at(0, 2) == CellKind::Free);
        CHECK(occ.at(0, 4) == CellKind::Free);
    }
    SECTION("Dodge beats Hurdle beats Hop beats Free; a weaker mark never downgrades") {
        occ.mark(0, 5, CellKind::Dodge);
        occ.mark(0, 5, CellKind::Hurdle);
        occ.mark(0, 5, CellKind::Hop);
        CHECK(occ.at(0, 5) == CellKind::Dodge);
        occ.mark(0, 5, CellKind::Free);
        CHECK(occ.at(0, 5) == CellKind::Dodge);
        occ.mark(0, 6, CellKind::Hop);
        occ.mark(0, 6, CellKind::Free);
        CHECK(occ.at(0, 6) == CellKind::Hop);
        occ.mark(0, 6, CellKind::Hurdle); // the taller piece is what the cell asks of a jump
        CHECK(occ.at(0, 6) == CellKind::Hurdle);
        occ.mark(0, 6, CellKind::Hop);
        CHECK(occ.at(0, 6) == CellKind::Hurdle);
        occ.mark(0, 6, CellKind::Dodge);
        CHECK(occ.at(0, 6) == CellKind::Dodge);
    }
    SECTION("out-of-range marks are ignored and out-of-range reads are Dodge") {
        occ.mark(2, 0, CellKind::Dodge);
        occ.mark(-2, 0, CellKind::Dodge);
        occ.mark(0, LaneOccupancy::kMeters, CellKind::Dodge);
        occ.mark(0, 1000, CellKind::Dodge);
        CHECK(occ.allFree());
        CHECK(occ.at(2, 0) == CellKind::Dodge);
        CHECK(occ.at(-2, 0) == CellKind::Dodge);
        CHECK(occ.at(0, LaneOccupancy::kMeters) == CellKind::Dodge);
        CHECK(occ.at(0, 11) == CellKind::Free); // the last real cell
    }
    SECTION("mark never allocates") {
        const std::size_t before = g_allocations;
        for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
            occ.mark(-1, m, CellKind::Hop);
            occ.mark(0, m, CellKind::Hurdle);
            occ.mark(1, m, CellKind::Dodge);
        }
        CHECK(g_allocations == before);
        CHECK_FALSE(occ.allFree());
    }
}

// ------------------------------------------------------------------ the validator
TEST_CASE("LaneOccupancy::of: a prefab without placements is all free", "[game][lanes]") {
    const LaneOccupancy occ = LaneOccupancy::of(ChunkPrefab{});
    CHECK(occ.allFree());
    CHECK(occ.zEnd() == 0.0F); // chunk-local: the grid sits at the origin
    for (int lane = -1; lane <= 1; ++lane) {
        for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
            CHECK(occ.at(lane, m) == CellKind::Free);
        }
    }
}

TEST_CASE("LaneOccupancy::of: a crate in a lane marks the cells it covers as Dodge",
          "[game][lanes]") {
    // A 1 m crate centred at local z = -3.5 covers 3.0..4.0 m from the entry: exactly cell 3.
    // One at z = -8 straddles 7.5..8.5: cells 7 and 8. A chunk is never allowed to do this; the
    // validator must still see it.
    ChunkPrefab prefab{.name = "crates", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(crateAsset(), math::Vec3(0.0F, 0.0F, -3.5F)));
    prefab.placements.push_back(place(crateAsset(), math::Vec3(2.0F, 0.0F, -8.0F)));

    const LaneOccupancy occ = LaneOccupancy::of(prefab);
    INFO(nonFreeCells(occ));
    CHECK_FALSE(occ.allFree());
    CHECK(occ.zEnd() == 0.0F);
    CHECK(occ.at(0, 3) == CellKind::Dodge);
    CHECK(occ.at(0, 2) == CellKind::Free);
    CHECK(occ.at(0, 4) == CellKind::Free);
    CHECK(occ.at(1, 7) == CellKind::Dodge);
    CHECK(occ.at(1, 8) == CellKind::Dodge);
    CHECK(occ.at(1, 6) == CellKind::Free);
    CHECK(occ.at(1, 9) == CellKind::Free);
    CHECK(occ.at(-1, 3) == CellKind::Free); // the other lanes see nothing
    CHECK(occ.at(-1, 8) == CellKind::Free);
    CHECK(occ.at(0, 8) == CellKind::Free);
}

TEST_CASE("LaneOccupancy::of: a wide box marks every lane whose band it overlaps",
          "[game][lanes]") {
    // Scaled 3.8 x across lane -1 and 0 (x from -2.9 to 0.9): both lanes, never lane +1 (its
    // band starts at x = 1).
    ChunkPrefab prefab{.name = "bar", .tags = {"kit"}, .placements = {}};
    game::Placement bar = place(crateAsset(), math::Vec3(-1.0F, 0.0F, -6.0F));
    bar.scale = 3.8F; // 3.8 m wide, 3.8 m tall, 3.8 m deep: cells 4..7
    prefab.placements.push_back(bar);

    const LaneOccupancy occ = LaneOccupancy::of(prefab);
    INFO(nonFreeCells(occ));
    for (std::size_t m = 4; m < 8; ++m) {
        CHECK(occ.at(-1, m) == CellKind::Dodge);
        CHECK(occ.at(0, m) == CellKind::Dodge);
        CHECK(occ.at(1, m) == CellKind::Free);
    }
    CHECK(occ.at(0, 3) == CellKind::Free);
    CHECK(occ.at(0, 8) == CellKind::Free);
}

TEST_CASE("LaneOccupancy::of: the lane bands tile the track, with no gap between lanes",
          "[game][lanes]") {
    // A band is a full lane wide: lane 0 is x in (-1, 1), lane +1 is (1, 3). A 0.4 m post on the
    // line between two lanes is in both, and the track ends at x = 3.
    const auto cellsWithPostAt = [](float x) {
        ChunkPrefab prefab{.name = "post", .tags = {"kit"}, .placements = {}};
        prefab.placements.push_back(place(crateAsset(), math::Vec3(x, 0.0F, -6.5F), 0.4F));
        return nonFreeCells(LaneOccupancy::of(prefab));
    };
    CHECK(cellsWithPostAt(0.0F) == "0:6 ");
    CHECK(cellsWithPostAt(0.5F) == "0:6 ");       // off the lane centre, still one lane
    CHECK(cellsWithPostAt(1.0F) == "0:6 1:6 ");   // between the lanes: where a lane change passes
    CHECK(cellsWithPostAt(-1.0F) == "-1:6 0:6 "); // and on the other side
    CHECK(cellsWithPostAt(2.7F) == "1:6 ");       // past the outer lane centre, inside the edge
    CHECK(cellsWithPostAt(3.1F) == "1:6 ");       // straddling the edge at x = 3
    CHECK(cellsWithPostAt(3.3F).empty());         // beside the track: scenery
    CHECK(cellsWithPostAt(-3.3F).empty());
}

TEST_CASE("LaneOccupancy::of: any height counts, a floor slab and an unresolved placement do not",
          "[game][lanes]") {
    // A lintel 4 m up, far above the head at the top of a jump, still counts in every lane it
    // spans: nothing over the track may claim to be solid. A slab whose top is at floor level and
    // a placement without a kit asset do not count; a crate on a raised slot does, against the
    // raised floor.
    const game::KitAsset lintel{.name = "lintel",
                                .file = "x",
                                .triangles = 1,
                                .boundsMin = math::Vec3(-3.0F, 0.0F, -0.2F),
                                .boundsMax = math::Vec3(3.0F, 0.5F, 0.2F),
                                .collider = game::ColliderKind::Box,
                                .light = std::nullopt};
    const game::KitAsset slab{.name = "slab",
                              .file = "x",
                              .triangles = 1,
                              .boundsMin = math::Vec3(-3.0F, 0.0F, -0.5F),
                              .boundsMax = math::Vec3(3.0F, 0.04F, 0.5F),
                              .collider = game::ColliderKind::Box,
                              .light = std::nullopt};
    ChunkPrefab prefab{.name = "filters", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(lintel, math::Vec3(0.0F, 4.0F, -2.0F)));
    prefab.placements.push_back(place(slab, math::Vec3(0.0F, 0.0F, -5.0F)));
    prefab.placements.push_back(place(crateAsset(), math::Vec3(2.0F, 0.0F, -9.0F)));
    prefab.placements.push_back({.assetName = "unresolved",
                                 .position = math::Vec3(-2.0F, 0.0F, -9.0F),
                                 .kitAsset = nullptr});
    // The lintel covers 1.8..2.2 m from the entry in all three lanes, the crate 8.5..9.5 in +1.
    const char* const expected = "-1:1 -1:2 0:1 0:2 1:1 1:2 1:8 1:9 ";

    SECTION("on a flat chunk") {
        const LaneOccupancy occ = LaneOccupancy::of(prefab);
        CHECK(nonFreeCells(occ) == expected);
        CHECK(occ.at(0, 5) == CellKind::Free);  // slab under the feet
        CHECK(occ.at(-1, 9) == CellKind::Free); // unresolved: skipped, never dereferenced
    }
    SECTION("a slab lifted 10 cm off the floor is a step, and counts") {
        prefab.placements[1].position.y = 0.1F;
        const LaneOccupancy occ = LaneOccupancy::of(prefab);
        CHECK(occ.at(0, 4) == CellKind::Dodge); // 4.5..5.5 m from the entry
        CHECK(occ.at(0, 5) == CellKind::Dodge);
    }
    SECTION("past a ramp the floor is the prefab's own profile, not y = 0") {
        // The floor climbs 2 m between 3 and 4 m from the entry. The lintel is before the ramp,
        // the slab and the crate after it.
        prefab.exitY = 2.0F;
        prefab.rampZ = -3.0F;
        prefab.rampLength = 1.0F;

        // Left at y = 0 they are now under the floor: buried, not in the way.
        CHECK(nonFreeCells(LaneOccupancy::of(prefab)) == "-1:1 -1:2 0:1 0:2 1:1 1:2 ");

        // Lifted onto the raised floor: the same answer as on the flat chunk.
        prefab.placements[1].position.y = 2.0F;
        prefab.placements[2].position.y = 2.0F;
        CHECK(nonFreeCells(LaneOccupancy::of(prefab)) == expected);

        // And 10 cm above that floor the slab is a step again.
        prefab.placements[1].position.y = 2.1F;
        const LaneOccupancy occ = LaneOccupancy::of(prefab);
        CHECK(occ.at(0, 4) == CellKind::Dodge);
        CHECK(occ.at(0, 5) == CellKind::Dodge);
    }
}

TEST_CASE("LaneOccupancy::of: a placement's box is turned about y, then moved to its position",
          "[game][lanes]") {
    // The corner asset at local (0.25, 0, -6.25): x in [0, 2], z in [0, 1] before the turn. Same
    // convention as math::rotateY (right-handed, Y up): x' = x c + z s, z' = -x s + z c. Every
    // quarter turn lands on its own cells; `expected` lists them the way nonFreeCells prints them.
    // The quarter-metre offsets keep the box edges off the cell and band lines, so a cosine that
    // is 4e-8 instead of 0 cannot tip a cell.
    struct Turn {
        float rotY;           // degrees
        const char* expected; // "lane:metre " per Dodge cell
        const char* what;
    };
    const Turn turn = GENERATE(
        Turn{.rotY = 0.0F, .expected = "0:5 0:6 1:5 1:6 ", .what = "as modelled: x 0..2, z 0..1"},
        Turn{.rotY = 90.0F,
             .expected = "0:6 0:7 0:8 1:6 1:7 1:8 ",
             .what = "x' = z, z' = -x: x 0..1, z -2..0"},
        Turn{.rotY = 180.0F, .expected = "-1:6 -1:7 0:6 0:7 ", .what = "both flip: x -2..0"},
        Turn{
            .rotY = -90.0F, .expected = "0:4 0:5 0:6 ", .what = "x' = -z, z' = x: x -1..0, z 0..2"},
        Turn{.rotY = 270.0F, .expected = "0:4 0:5 0:6 ", .what = "270 equals -90"},
        Turn{.rotY = 360.0F, .expected = "0:5 0:6 1:5 1:6 ", .what = "a full turn"},
        // Not a quarter turn: the box encloses the turned shape, x 0..2.12 and z -1.41..0.71,
        // so it only grows.
        Turn{.rotY = 45.0F, .expected = "0:5 0:6 0:7 1:5 1:6 1:7 ", .what = "enclosing box"});
    ChunkPrefab prefab{.name = "turned", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(
        place(cornerAsset(), math::Vec3(0.25F, 0.0F, -6.25F), 1.0F, turn.rotY));

    INFO(turn.rotY << " degrees, " << turn.what);
    CHECK(nonFreeCells(LaneOccupancy::of(prefab)) == turn.expected);
}

TEST_CASE("LaneOccupancy::of: a placement's box scales about the pivot, not the centre",
          "[game][lanes]") {
    // The corner asset doubled at local (0, 0, -6.5): x in [0, 4], z in [-6.5, -4.5]. Scaling
    // about its centre would reach back to z = -7 and across x = -1 instead.
    ChunkPrefab prefab{.name = "scaled", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(cornerAsset(), math::Vec3(0.0F, 0.0F, -6.5F), 2.0F));
    const LaneOccupancy occ = LaneOccupancy::of(prefab);
    CHECK(nonFreeCells(occ) == "0:4 0:5 0:6 1:4 1:5 1:6 ");
}

TEST_CASE("LaneOccupancy::of: boxes past the chunk's edges are clamped to it", "[game][lanes]") {
    ChunkPrefab prefab{.name = "edges", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(crateAsset(), math::Vec3(0.0F, 0.0F, 0.0F)));    // half out
    prefab.placements.push_back(place(crateAsset(), math::Vec3(-2.0F, 0.0F, -12.0F))); // half out

    const LaneOccupancy occ = LaneOccupancy::of(prefab);
    INFO(nonFreeCells(occ));
    CHECK(occ.at(0, 0) == CellKind::Dodge);
    CHECK(occ.at(0, 1) == CellKind::Free);
    CHECK(occ.at(-1, 11) == CellKind::Dodge);
    CHECK(occ.at(-1, 10) == CellKind::Free);
}

TEST_CASE("LaneOccupancy::of: the cube fixtures block lanes, as no kit chunk may",
          "[game][lanes][assets]") {
    // cube_slalom: four 1 m boxes (scale 1.67 of the 0.6 m box, pivot at the bottom) in lanes
    // -1, 0, +1, -1 at local z -2, -5, -8, -11: each straddles a metre line, so two cells each.
    const LoadedChunk slalom = loadFixture("cube_slalom");
    const LaneOccupancy s = LaneOccupancy::of(slalom.prefab);
    INFO(nonFreeCells(s));
    CHECK_FALSE(s.allFree());
    CHECK(s.at(-1, 1) == CellKind::Dodge);
    CHECK(s.at(-1, 2) == CellKind::Dodge);
    CHECK(s.at(0, 4) == CellKind::Dodge);
    CHECK(s.at(0, 5) == CellKind::Dodge);
    CHECK(s.at(1, 7) == CellKind::Dodge);
    CHECK(s.at(1, 8) == CellKind::Dodge);
    CHECK(s.at(-1, 10) == CellKind::Dodge);
    CHECK(s.at(-1, 11) == CellKind::Dodge);
    CHECK(s.at(0, 1) == CellKind::Free); // at every box the other two lanes are open
    CHECK(s.at(1, 1) == CellKind::Free);
    CHECK(s.at(-1, 4) == CellKind::Free);
    CHECK(s.at(1, 4) == CellKind::Free);

    // cube_wall: two small boxes (0.36 m tall, still above the 5 cm floor threshold) in lanes -1
    // and 0 at z -3, two 1 m boxes in lanes 0 and +1 at z -9.
    const LoadedChunk wall = loadFixture("cube_wall");
    const LaneOccupancy w = LaneOccupancy::of(wall.prefab);
    INFO(nonFreeCells(w));
    CHECK(w.at(-1, 2) == CellKind::Dodge);
    CHECK(w.at(0, 2) == CellKind::Dodge);
    CHECK(w.at(1, 2) == CellKind::Free);
    CHECK(w.at(0, 8) == CellKind::Dodge);
    CHECK(w.at(1, 8) == CellKind::Dodge);
    CHECK(w.at(-1, 8) == CellKind::Free);

    // cube_empty is a floor only.
    const LoadedChunk empty = loadFixture("cube_empty");
    CHECK(LaneOccupancy::of(empty.prefab).allFree());
}

TEST_CASE("LaneOccupancy::of never allocates", "[game][lanes][assets]") {
    const LoadedChunk slalom = loadFixture("cube_slalom");
    const std::size_t before = g_allocations;
    for (int i = 0; i < 100; ++i) {
        const LaneOccupancy occ = LaneOccupancy::of(slalom.prefab);
        CHECK_FALSE(occ.allFree());
    }
    CHECK(g_allocations == before);
}
