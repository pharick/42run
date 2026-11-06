// M3.6: the lanes - the track's lane constants (game/lanes.hpp) and the lane grid
// (game/lane_occupancy.hpp), a slot as 3 lanes x 12 metres of CellKind. The spawners write it with
// mark() and read it with at(); of() rasterises a chunk's own box colliders and is the validator
// behind the kit invariant "a chunk never blocks a lane" (allFree). Pure logic: chunk files are
// resolved against the loaded Kit by hand, no GL.

#include "engine/math/vec.hpp"
#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/lanes.hpp"
#include "game/track.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstddef>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
using game::CellKind;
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
// ChunkLibrary::resolveAssets does it (without the mesh registry: the grid needs no meshes).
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

// A unit crate asset for hand-built prefabs: 1 x 1 x 1 m, pivot at the bottom centre.
const game::KitAsset& crateAsset() {
    static const game::KitAsset crate{.name = "crate",
                                      .file = "x",
                                      .triangles = 1,
                                      .boundsMin = math::Vec3(-0.5F, 0.0F, -0.5F),
                                      .boundsMax = math::Vec3(0.5F, 1.0F, 0.5F),
                                      .collider = game::ColliderKind::Box};
    return crate;
}

game::Placement place(const game::KitAsset& asset, math::Vec3 at, float scale = 1.0F) {
    return {.assetName = asset.name,
            .position = at,
            .rotY = 0.0F,
            .scale = scale,
            .kitAsset = &asset,
            .meshId = std::nullopt};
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
    STATIC_CHECK(CellKind::Free < CellKind::Jump);
    STATIC_CHECK(CellKind::Jump < CellKind::Dodge);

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
        occ.mark(0, 3, CellKind::Jump);
        CHECK(occ.at(0, 3) == CellKind::Jump);
        CHECK_FALSE(occ.allFree());
        occ.mark(1, 3, CellKind::Dodge);
        CHECK(occ.at(1, 3) == CellKind::Dodge);
        CHECK(occ.at(-1, 3) == CellKind::Free); // neighbours untouched
        CHECK(occ.at(0, 2) == CellKind::Free);
        CHECK(occ.at(0, 4) == CellKind::Free);
    }
    SECTION("Dodge beats Jump beats Free; a weaker mark never downgrades") {
        occ.mark(0, 5, CellKind::Dodge);
        occ.mark(0, 5, CellKind::Jump);
        CHECK(occ.at(0, 5) == CellKind::Dodge);
        occ.mark(0, 5, CellKind::Free);
        CHECK(occ.at(0, 5) == CellKind::Dodge);
        occ.mark(0, 6, CellKind::Jump);
        occ.mark(0, 6, CellKind::Free);
        CHECK(occ.at(0, 6) == CellKind::Jump);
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
            occ.mark(-1, m, CellKind::Jump);
            occ.mark(1, m, CellKind::Dodge);
        }
        CHECK(g_allocations == before);
        CHECK_FALSE(occ.allFree());
    }
}

// ------------------------------------------------------------------ the validator
TEST_CASE("LaneOccupancy::of: an empty slot is all free", "[game][lanes]") {
    const PlacedChunk empty{.zStart = -24.0F, .prefab = nullptr};
    const LaneOccupancy occ = LaneOccupancy::of(empty);
    CHECK(occ.allFree());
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

    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, -24.0F));
    INFO(nonFreeCells(occ));
    CHECK_FALSE(occ.allFree());
    CHECK(occ.zEnd() == -24.0F);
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
    // Scaled 3.8 x across lane -1 and 0 (x from -2.9 to 0.9): both lanes, never lane +1 (band
    // starts at 1.55).
    ChunkPrefab prefab{.name = "bar", .tags = {"kit"}, .placements = {}};
    game::Placement bar = place(crateAsset(), math::Vec3(-1.0F, 0.0F, -6.0F));
    bar.scale = 3.8F; // 3.8 m wide, 3.8 m tall, 3.8 m deep: cells 4..7
    prefab.placements.push_back(bar);

    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, -12.0F));
    INFO(nonFreeCells(occ));
    for (std::size_t m = 4; m < 8; ++m) {
        CHECK(occ.at(-1, m) == CellKind::Dodge);
        CHECK(occ.at(0, m) == CellKind::Dodge);
        CHECK(occ.at(1, m) == CellKind::Free);
    }
    CHECK(occ.at(0, 3) == CellKind::Free);
    CHECK(occ.at(0, 8) == CellKind::Free);
}

TEST_CASE("LaneOccupancy::of: height filter and unresolved placements", "[game][lanes]") {
    // A lintel whose bottom is above the player's head, a slab whose top is at floor level and
    // a placement without a kit asset do not count; a crate on a raised slot does, against the
    // raised floor.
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
    ChunkPrefab prefab{.name = "filters", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(lintel, math::Vec3(0.0F, 2.0F, -2.0F)));
    prefab.placements.push_back(place(slab, math::Vec3(0.0F, 0.0F, -5.0F)));
    prefab.placements.push_back(place(crateAsset(), math::Vec3(2.0F, 0.0F, -9.0F)));
    prefab.placements.push_back({.assetName = "unresolved",
                                 .position = math::Vec3(-2.0F, 0.0F, -9.0F),
                                 .kitAsset = nullptr,
                                 .meshId = std::nullopt});

    SECTION("at floor level") {
        const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, 0.0F));
        INFO(nonFreeCells(occ));
        CHECK(occ.at(0, 2) == CellKind::Free);  // lintel above the head
        CHECK(occ.at(0, 5) == CellKind::Free);  // slab under the feet
        CHECK(occ.at(1, 8) == CellKind::Dodge); // the crate, 8.5..9.5
        CHECK(occ.at(1, 9) == CellKind::Dodge);
        CHECK(occ.at(-1, 9) == CellKind::Free); // unresolved: skipped, never dereferenced
    }
    SECTION("raised by 2 m the same answer: boxes and floor shift together") {
        const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, -60.0F, 2.0F));
        INFO(nonFreeCells(occ));
        CHECK(occ.at(0, 2) == CellKind::Free);
        CHECK(occ.at(1, 8) == CellKind::Dodge);
        CHECK(occ.at(1, 9) == CellKind::Dodge);
    }
}

TEST_CASE("LaneOccupancy::of: boxes past the slot's edges are clamped to it", "[game][lanes]") {
    ChunkPrefab prefab{.name = "edges", .tags = {"kit"}, .placements = {}};
    prefab.placements.push_back(place(crateAsset(), math::Vec3(0.0F, 0.0F, 0.0F)));    // half out
    prefab.placements.push_back(place(crateAsset(), math::Vec3(-2.0F, 0.0F, -12.0F))); // half out

    const LaneOccupancy occ = LaneOccupancy::of(slotEndingAt(prefab, -12.0F));
    INFO(nonFreeCells(occ));
    CHECK(occ.at(0, 0) == CellKind::Dodge);
    CHECK(occ.at(0, 1) == CellKind::Free);
    CHECK(occ.at(-1, 11) == CellKind::Dodge);
    CHECK(occ.at(-1, 10) == CellKind::Free);
}

TEST_CASE("LaneOccupancy::of: the cube fixtures block lanes, as test chunks may",
          "[game][lanes][assets]") {
    // cube_slalom: four 1 m boxes (scale 1.67 of the 0.6 m box, pivot at the bottom) in lanes
    // -1, 0, +1, -1 at local z -2, -5, -8, -11: each straddles a metre line, so two cells each.
    const LoadedChunk slalom = loadResolved("cube_slalom");
    const LaneOccupancy s = LaneOccupancy::of(slotEndingAt(slalom.prefab, -24.0F));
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
    const LoadedChunk wall = loadResolved("cube_wall");
    const LaneOccupancy w = LaneOccupancy::of(slotEndingAt(wall.prefab, -24.0F));
    INFO(nonFreeCells(w));
    CHECK(w.at(-1, 2) == CellKind::Dodge);
    CHECK(w.at(0, 2) == CellKind::Dodge);
    CHECK(w.at(1, 2) == CellKind::Free);
    CHECK(w.at(0, 8) == CellKind::Dodge);
    CHECK(w.at(1, 8) == CellKind::Dodge);
    CHECK(w.at(-1, 8) == CellKind::Free);

    // cube_empty is a floor only.
    const LoadedChunk empty = loadResolved("cube_empty");
    CHECK(LaneOccupancy::of(slotEndingAt(empty.prefab, -24.0F)).allFree());
}

TEST_CASE("LaneOccupancy::of never allocates", "[game][lanes][assets]") {
    const LoadedChunk slalom = loadResolved("cube_slalom");
    const PlacedChunk slot = slotEndingAt(slalom.prefab, -24.0F);
    const std::size_t before = g_allocations;
    for (int i = 0; i < 100; ++i) {
        const LaneOccupancy occ = LaneOccupancy::of(slot);
        CHECK_FALSE(occ.allFree());
    }
    CHECK(g_allocations == before);
}
