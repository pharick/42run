// M3.6: game::ObstacleField - the obstacle kinds resolved from the kit's `obstacle` lines, the
// pattern spawner on the lane grid (opening, gap, ramp margin, context, mirroring), the pooled
// obstacles with their cached boxes, hit(), tick() and the occupancy the coin spawner reads.
// The field is built from the kit alone: pure logic, no GL. A spec's mesh is its asset's index.

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/aabb.hpp"
#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/obstacles.hpp"
#include "game/player.hpp"
#include "game/track.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using game::CellKind;
using game::ChunkPrefab;
using game::Kit;
using game::LaneOccupancy;
using game::Obstacle;
using game::ObstacleContext;
using game::ObstacleField;
using game::ObstacleSpec;
using game::PlacedChunk;

namespace {

const float kJumpTop = game::PlayerTuning{}.maxJumpTop(); // 1.05 m with the stock tuning

// The real kit: what Game::create hands the field.
struct Assets {
    Kit kit;

    Assets() {
        CaptureStderr capture;
        REQUIRE(kit.load(fs::path(platform::fs::assetRoot()) / "kit.txt"));
    }

    // A field over the real kit; aborts instead of leaving an unchecked optional.
    [[nodiscard]] ObstacleField field(std::uint32_t seed, float maxJumpTop = kJumpTop) const {
        std::optional<ObstacleField> out =
            ObstacleField::create(kit, game::SpawnTuning{}, maxJumpTop, seed);
        if (!out) {
            std::abort();
        }
        return *out;
    }
};

// A chunk file resolved against the kit by hand, like ChunkLibrary::resolveAssets does it.
ChunkPrefab loadResolved(const Kit& kit, std::string_view chunkName) {
    const fs::path root = platform::fs::assetRoot();
    const CaptureStderr capture;
    std::optional<ChunkPrefab> parsed =
        game::loadChunk(root / "chunks" / (std::string(chunkName) + ".chunk"));
    INFO(capture.str());
    REQUIRE(parsed.has_value());
    ChunkPrefab prefab = std::move(parsed).value_or(ChunkPrefab{});
    for (game::Placement& p : prefab.placements) {
        p.kitAsset = kit.find(p.assetName);
        REQUIRE(p.kitAsset != nullptr);
    }
    return prefab;
}

// A slot whose entry edge is at `zEnd` (world), so chunk-local z = world z - zEnd.
PlacedChunk slotEndingAt(const ChunkPrefab& prefab, float zEnd, float baseY = 0.0F) {
    return PlacedChunk{.zStart = zEnd - ChunkPrefab::kLength, .baseY = baseY, .prefab = &prefab};
}

// `count` consecutive slots of `prefab` from the start line down -z: slot i spans
// [-12 (i + 1), -12 i).
std::vector<PlacedChunk> run(const ChunkPrefab& prefab, std::size_t count) {
    std::vector<PlacedChunk> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(slotEndingAt(prefab, -ChunkPrefab::kLength * static_cast<float>(i)));
    }
    return out;
}

std::vector<const Obstacle*> liveItems(const ObstacleField& field) {
    std::vector<const Obstacle*> out;
    for (const Obstacle& o : field.items()) {
        if (o.live) {
            out.push_back(&o);
        }
    }
    // Nearest the start line first: the order a runner meets them.
    std::ranges::sort(
        out, [](const Obstacle* a, const Obstacle* b) { return a->position.z > b->position.z; });
    return out;
}

const ObstacleSpec* specNamed(const ObstacleField& field, std::string_view name) {
    for (const ObstacleSpec& s : field.specs()) {
        if (s.asset->name == name) {
            return &s;
        }
    }
    return nullptr;
}

} // namespace

// ------------------------------------------------------------------ the pattern table
TEST_CASE("The pattern table: every piece off the anchor lane, the first one always unlocked",
          "[game][obstacles]") {
    STATIC_CHECK(game::kPatterns.size() == game::kPatternCount);
    STATIC_CHECK(game::kPatterns[0].minProgress == 0.0F);
    int total = 0;
    for (const game::PatternSpec& p : game::kPatterns) {
        INFO("pattern with " << p.cells.size() << " pieces");
        CHECK(p.weight > 0);
        CHECK(p.minProgress >= 0.0F);
        CHECK(p.minProgress <= 1.0F);
        CHECK_FALSE(p.cells.empty());
        for (const game::PatternCell& c : p.cells) {
            CHECK(c.dLane != 0); // the anchor lane stays open
            CHECK(c.dMetre >= 0);
            CHECK(c.dMetre < 4); // a pattern is compact: it never spans more than four cells
            CHECK(c.kind != CellKind::Free);
        }
        if (p.twoLanePiece) {
            CHECK(p.cells.size() == 1); // the low bar is the only two-lane kind
            CHECK(p.cells[0].kind == CellKind::Jump);
        }
        total += p.weight;
    }
    CHECK(total == 100);
}

// ------------------------------------------------------------------ create
TEST_CASE("ObstacleField::create resolves the kit's obstacle lines into classified specs",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ObstacleField field = assets.field(1);

    SECTION("eight kinds, in kit order, each pointing at its kit asset and its mesh") {
        REQUIRE(field.specs().size() == 8);
        REQUIRE(field.specs().size() == assets.kit.obstacles().size());
        for (std::size_t i = 0; i < field.specs().size(); ++i) {
            const ObstacleSpec& s = field.specs()[i];
            const game::KitObstacle& ko = assets.kit.obstacles()[i];
            INFO(ko.asset);
            REQUIRE(s.asset != nullptr);
            CHECK(s.asset == assets.kit.find(ko.asset));
            CHECK(s.asset->collider == game::ColliderKind::Box);
            CHECK(s.lanes == ko.lanes);
            CHECK(s.context == ko.context);
            // The mesh to draw is the asset's own: its position in the kit.
            CHECK(&assets.kit.assets()[s.asset->index] == s.asset);
        }
    }
    SECTION("the class comes from the box top against maxJumpTop") {
        for (const ObstacleSpec& s : field.specs()) {
            INFO(s.asset->name << " top " << s.asset->boundsMax.y);
            CHECK(s.cellKind ==
                  (s.asset->boundsMax.y <= kJumpTop ? CellKind::Jump : CellKind::Dodge));
        }
        // The stock kit: a 1.25 m jump with 0.2 m of clearance takes the metre-high pieces and
        // not the stacks.
        REQUIRE(specNamed(field, "crate") != nullptr);
        REQUIRE(specNamed(field, "box_stack") != nullptr);
        REQUIRE(specNamed(field, "chair_stack") != nullptr);
        REQUIRE(specNamed(field, "low_bar") != nullptr);
        CHECK(specNamed(field, "crate")->cellKind == CellKind::Jump);
        CHECK(specNamed(field, "barrier")->cellKind == CellKind::Jump);
        CHECK(specNamed(field, "turnstile")->cellKind == CellKind::Jump);
        CHECK(specNamed(field, "low_bar")->cellKind == CellKind::Jump);
        CHECK(specNamed(field, "box_stack")->cellKind == CellKind::Dodge);
        CHECK(specNamed(field, "chair_stack")->cellKind == CellKind::Dodge);
        CHECK(specNamed(field, "low_bar")->lanes == 2);
    }
    SECTION("a lower jump reclassifies: with a 0.5 m ceiling only the low pieces stay jumpable") {
        const ObstacleField low = assets.field(1, 0.5F);
        std::size_t jumpable = 0;
        for (const ObstacleSpec& s : low.specs()) {
            jumpable += s.cellKind == CellKind::Jump ? 1 : 0;
            CHECK((s.cellKind == CellKind::Dodge || s.asset->boundsMax.y <= 0.5F));
        }
        CHECK(jumpable > 0);
        CHECK(jumpable < low.specs().size());
    }
    SECTION("the data fact the outdoor context lives with: every Dodge kind is indoor") {
        // Outdoor chunks get jump pieces only until the kit gains an any/outdoor dodge asset.
        for (const ObstacleSpec& s : field.specs()) {
            if (s.cellKind == CellKind::Dodge) {
                CHECK(s.context == ObstacleContext::Indoor);
            }
        }
    }
    SECTION("a field starts empty") {
        CHECK(field.liveCount() == 0);
        CHECK(field.items().size() == ObstacleField::kPoolSize);
        for (const Obstacle& o : field.items()) {
            CHECK_FALSE(o.live);
        }
    }
}

TEST_CASE("ObstacleField::create fails with a reason when the kit cannot fill the patterns",
          "[game][obstacles][assets]") {
    const Assets assets;
    CaptureStderr capture;

    SECTION("a jump so high that nothing needs dodging") {
        CHECK_FALSE(ObstacleField::create(assets.kit, game::SpawnTuning{}, 10.0F, 1).has_value());
        CHECK(capture.str().find("dodge") != std::string::npos);
        CHECK(capture.str().starts_with("game: "));
    }
    SECTION("a jump so low that nothing can be jumped") {
        CHECK_FALSE(ObstacleField::create(assets.kit, game::SpawnTuning{}, 0.0F, 1).has_value());
        CHECK(capture.str().find("jump") != std::string::npos);
    }
    SECTION("a kit without obstacle lines") {
        const TempDir tmp;
        Kit bare;
        REQUIRE(bare.load(tmp.write("bare.txt", "asset crate models/crate.obj 156 -0.51 0 -0.51 "
                                                "0.51 1 0.51 box\n")));
        CHECK_FALSE(ObstacleField::create(bare, game::SpawnTuning{}, kJumpTop, 1).has_value());
        CHECK(capture.str().find("jump") != std::string::npos);
    }
    SECTION("one kind of each class is enough, and no model file is ever opened") {
        // Neither OBJ exists: the field reads the kit's bounds, never the meshes.
        const TempDir tmp;
        Kit twoKinds;
        REQUIRE(twoKinds.load(tmp.write(
            "two_kinds.txt", "asset crate models/crate.obj 156 -0.51 0 -0.51 0.51 1 0.51 box\n"
                             "obstacle crate 1 any\n"
                             "asset tower models/tower.obj 12 -0.5 0 -0.5 0.5 2 0.5 box\n"
                             "obstacle tower 1 any\n")));
        const std::optional<ObstacleField> field =
            ObstacleField::create(twoKinds, game::SpawnTuning{}, kJumpTop, 1);
        CHECK(capture.str().empty());
        REQUIRE(field.has_value());
        if (field) {
            REQUIRE(field->specs().size() == 2);
            CHECK(field->specs()[0].cellKind == game::CellKind::Jump);  // 1 m: under the jump top
            CHECK(field->specs()[1].cellKind == game::CellKind::Dodge); // 2 m: over it
            CHECK(field->specs()[0].asset->index == 0);
            CHECK(field->specs()[1].asset->index == 1);
        }
    }
    SECTION("the diagnostics are one line each, lower case, no trailing period") {
        (void)ObstacleField::create(assets.kit, game::SpawnTuning{}, 10.0F, 1);
        const std::string line = capture.str();
        REQUIRE_FALSE(line.empty());
        CHECK(std::ranges::count(line, '\n') == 1);
        CHECK(line.back() == '\n');
        CHECK(line[line.size() - 2] != '.');
    }
}

// ------------------------------------------------------------------ the spawn tuning
TEST_CASE("ObstacleField::gapCells: one second at speed, never under minGapCells",
          "[game][obstacles][assets]") {
    const Assets assets;
    ObstacleField field = assets.field(1);
    STATIC_CHECK(game::SpawnTuning{}.minGapCells == 6);
    STATIC_CHECK(game::SpawnTuning{}.minGapSeconds == 1.0F);
    STATIC_CHECK(game::SpawnTuning{}.openingMeters == 30.0F);
    STATIC_CHECK(ObstacleField::kRampMargin == 1);

    SECTION("the shipped rhythm") {
        CHECK(field.gapCells(8.0F) == 8);
        CHECK(field.gapCells(16.0F) == 16);
        CHECK(field.gapCells(8.1F) == 9); // rounded up: a whole cell more
        CHECK(field.gapCells(3.0F) == 6);
        CHECK(field.gapCells(0.0F) == 6);
        CHECK(field.gapCells(-5.0F) == 6);
    }
    SECTION("setTuning changes the gap from the next call on") {
        field.setTuning({.openingMeters = 30.0F, .minGapSeconds = 0.5F, .minGapCells = 2});
        CHECK(field.gapCells(8.0F) == 4);
        CHECK(field.gapCells(16.0F) == 8);
        CHECK(field.gapCells(1.0F) == 2);
        field.setTuning({.openingMeters = 30.0F, .minGapSeconds = 2.0F, .minGapCells = 20});
        CHECK(field.gapCells(8.0F) == 20);
        CHECK(field.gapCells(16.0F) == 32);
    }
}

TEST_CASE("ObstacleField::setMaxJumpTop re-classifies every kind", "[game][obstacles][assets]") {
    const Assets assets;
    ObstacleField field = assets.field(1);
    const auto jumps = [&] {
        std::size_t n = 0;
        for (const ObstacleSpec& s : field.specs()) {
            n += s.cellKind == game::CellKind::Jump ? 1 : 0;
        }
        return n;
    };
    const std::size_t shipped = jumps();
    CHECK(shipped > 0);
    CHECK(shipped < field.specs().size());

    field.setMaxJumpTop(100.0F); // everything clears
    CHECK(jumps() == field.specs().size());
    field.setMaxJumpTop(0.0F); // nothing does
    CHECK(jumps() == 0);
    field.setMaxJumpTop(kJumpTop); // back to the shipped split
    CHECK(jumps() == shipped);
    for (const ObstacleSpec& s : field.specs()) {
        INFO(s.asset->name);
        CHECK((s.cellKind == game::CellKind::Jump) == (s.asset->boundsMax.y <= kJumpTop));
    }
}

TEST_CASE("ObstacleField::contextOf: the outdoor tag, else indoor", "[game][obstacles]") {
    ChunkPrefab bridge;
    bridge.tags = {"kit", "outdoor"};
    ChunkPrefab lab;
    lab.tags = {"kit", "lab"};
    ChunkPrefab bare;
    CHECK(ObstacleField::contextOf(bridge) == ObstacleContext::Outdoor);
    CHECK(ObstacleField::contextOf(lab) == ObstacleContext::Indoor);
    CHECK(ObstacleField::contextOf(bare) == ObstacleContext::Indoor);
}

TEST_CASE("ObstacleField::transformOf is a translation to the obstacle's position",
          "[game][obstacles]") {
    const Obstacle o{.position = math::Vec3(2.0F, 1.0F, -40.5F),
                     .box = {},
                     .spec = 0,
                     .lane = 1,
                     .metre = 4,
                     .slotZEnd = -36.0F,
                     .live = true};
    const math::Mat4 m = ObstacleField::transformOf(o);
    CHECK(math::transformPoint(m, math::Vec3(0.0F, 0.0F, 0.0F)) == o.position);
    CHECK(math::transformDirection(m, math::Vec3(1.0F, 0.0F, 0.0F)) ==
          math::Vec3(1.0F, 0.0F, 0.0F));
    CHECK(math::transformDirection(m, math::Vec3(0.0F, 0.0F, 1.0F)) ==
          math::Vec3(0.0F, 0.0F, 1.0F));
}

// ------------------------------------------------------------------ fill
TEST_CASE("ObstacleField::fill puts every piece on the grid: lane, cell centre, floor, box",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(3);
    field.fill(slots, 8.0F, 1.0F, 1.0F); // full density, every pattern unlocked
    const std::vector<const Obstacle*> live = liveItems(field);
    REQUIRE(live.size() > 10);

    for (const Obstacle* o : live) {
        const ObstacleSpec& spec = field.specOf(*o);
        INFO(spec.asset->name << " lane " << o->lane << " metre " << o->metre << " at z "
                              << o->position.z);
        // Inside a slot, at the centre of its cell, on that slot's floor.
        const PlacedChunk* slot = nullptr;
        for (const PlacedChunk& s : slots) {
            if (s.contains(o->position.z)) {
                slot = &s;
            }
        }
        REQUIRE(slot != nullptr);
        CHECK(o->slotZEnd == slot->zEnd());
        CHECK(o->metre < LaneOccupancy::kMeters);
        const LaneOccupancy grid(slot->zEnd());
        CHECK(o->position.z == grid.zOfCell(o->metre));
        CHECK(o->position.y == slot->floorAt(o->position.z));
        // x: a one-lane piece on its lane centre, a two-lane piece between its two lanes, and
        // every lane it covers exists.
        CHECK(o->lane >= -1);
        CHECK(o->lane + spec.lanes - 1 <= 1);
        CHECK(o->position.x ==
              (2.0F * static_cast<float>(o->lane)) + static_cast<float>(spec.lanes - 1));
        // The box is the asset's bounds at that position: what hit() tests.
        CHECK(o->box.min == o->position + spec.asset->boundsMin);
        CHECK(o->box.max == o->position + spec.asset->boundsMax);
        CHECK(o->spec < field.specs().size());
    }

    SECTION("nothing inside the opening, then pieces all the way down") {
        for (const Obstacle* o : live) {
            CHECK(o->position.z <= -game::SpawnTuning{}.openingMeters);
        }
        CHECK(live.back()->position.z < -90.0F);
    }
    SECTION("solvable by construction: at every metre of every slot a lane is open") {
        for (const PlacedChunk& slot : slots) {
            const LaneOccupancy grid = field.occupancyOf(slot);
            for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
                const bool open = grid.at(-1, m) == CellKind::Free ||
                                  grid.at(0, m) == CellKind::Free ||
                                  grid.at(1, m) == CellKind::Free;
                INFO("slot ending at " << slot.zEnd() << " metre " << m);
                CHECK(open);
            }
        }
    }
    SECTION("no two pieces share a cell, and a two-lane piece owns both of its cells") {
        std::set<std::pair<float, int>> cells; // (z, lane)
        for (const Obstacle* o : live) {
            const int laneCount = field.specOf(*o).lanes;
            for (int i = 0; i < laneCount; ++i) {
                const bool inserted = cells.insert({o->position.z, o->lane + i}).second;
                CHECK(inserted);
            }
        }
    }
    SECTION("the gap: a piece after another one is a pattern mate or at least the gap away") {
        // Walking down the track, the distance from one piece to the next farther one is either
        // inside a pattern (under four cells) or at least gapCells(8) = 8 cells.
        for (std::size_t i = 0; i + 1 < live.size(); ++i) {
            const float d = live[i]->position.z - live[i + 1]->position.z;
            INFO("from z " << live[i]->position.z << " to " << live[i + 1]->position.z);
            CHECK((d < 4.0F || d >= static_cast<float>(field.gapCells(8.0F))));
        }
    }
    SECTION("every pattern of the table shows up at full progress over a long run") {
        bool twoLane = false;
        bool pair = false;   // two pieces at one z
        bool follow = false; // two pieces three cells apart
        for (std::size_t i = 0; i < live.size(); ++i) {
            twoLane = twoLane || field.specOf(*live[i]).lanes == 2;
            for (std::size_t j = i + 1; j < live.size(); ++j) {
                const float d = live[i]->position.z - live[j]->position.z;
                pair = pair || d == 0.0F;
                follow = follow || d == 3.0F;
            }
        }
        // Nine slots is a small sample; walk further for the rarer patterns.
        ObstacleField more = assets.field(3);
        std::vector<PlacedChunk> ahead = slots;
        for (int round = 0; round < 40 && !(twoLane && pair && follow); ++round) {
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
            more.fill(ahead, 8.0F, 1.0F, 1.0F);
            const std::vector<const Obstacle*> batch = liveItems(more);
            for (std::size_t i = 0; i < batch.size(); ++i) {
                twoLane = twoLane || more.specOf(*batch[i]).lanes == 2;
                for (std::size_t j = i + 1; j < batch.size(); ++j) {
                    const float d = batch[i]->position.z - batch[j]->position.z;
                    pair = pair || d == 0.0F;
                    follow = follow || d == 3.0F;
                }
            }
            more.tick(ahead.front().zStart - 1000.0F); // retire everything: keep the pool free
        }
        CHECK(twoLane);
        CHECK(pair);
        CHECK(follow);
    }
}

TEST_CASE("ObstacleField::fill: density and progress gate what spawns",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);

    SECTION("density 0 spawns nothing, density 1 fills every candidate") {
        ObstacleField none = assets.field(5);
        none.fill(slots, 8.0F, 0.5F, 0.0F);
        CHECK(none.liveCount() == 0);
        ObstacleField all = assets.field(5);
        all.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(all.liveCount() > 0);
        // 78 m past the opening at one pattern per 8 to 11 cells: at least six patterns.
        CHECK(all.liveCount() >= 6);
    }
    SECTION("a mid density spawns fewer than full density") {
        ObstacleField some = assets.field(5);
        some.fill(slots, 8.0F, 0.5F, 0.15F);
        ObstacleField all = assets.field(5);
        all.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(some.liveCount() < all.liveCount());
    }
    SECTION("progress 0: single one-lane pieces only, never two at one z") {
        ObstacleField field = assets.field(8);
        field.fill(slots, 8.0F, 0.0F, 1.0F);
        const std::vector<const Obstacle*> live = liveItems(field);
        REQUIRE_FALSE(live.empty());
        for (std::size_t i = 0; i < live.size(); ++i) {
            CHECK(field.specOf(*live[i]).lanes == 1);
            if (i + 1 < live.size()) {
                CHECK(live[i]->position.z - live[i + 1]->position.z >= 8.0F);
            }
        }
    }
    SECTION("a faster run spreads the patterns out") {
        ObstacleField slow = assets.field(8);
        slow.fill(slots, 8.0F, 0.0F, 1.0F);
        ObstacleField fast = assets.field(8);
        fast.fill(slots, 16.0F, 0.0F, 1.0F);
        CHECK(fast.liveCount() < slow.liveCount());
        const std::vector<const Obstacle*> live = liveItems(fast);
        for (std::size_t i = 0; i + 1 < live.size(); ++i) {
            CHECK(live[i]->position.z - live[i + 1]->position.z >= 16.0F);
        }
    }
}

TEST_CASE("ObstacleField::fill respects the slot's context and keeps off the ramp",
          "[game][obstacles][assets]") {
    const Assets assets;

    SECTION("an outdoor chunk never gets an indoor-only kind, an indoor one never the turnstile") {
        const ChunkPrefab bridge = loadResolved(assets.kit, "sky_walk");
        const ChunkPrefab lab = loadResolved(assets.kit, "desk_area");
        REQUIRE(ObstacleField::contextOf(bridge) == ObstacleContext::Outdoor);
        REQUIRE(ObstacleField::contextOf(lab) == ObstacleContext::Indoor);
        ObstacleField out = assets.field(2);
        out.fill(run(bridge, 9), 8.0F, 1.0F, 1.0F);
        REQUIRE(out.liveCount() > 0);
        for (const Obstacle* o : liveItems(out)) {
            const ObstacleSpec& s = out.specOf(*o);
            INFO(s.asset->name);
            CHECK(s.context != ObstacleContext::Indoor);
            CHECK(s.cellKind == CellKind::Jump); // no outdoor dodge kind in the kit (yet)
        }
        ObstacleField in = assets.field(2);
        in.fill(run(lab, 9), 8.0F, 1.0F, 1.0F);
        REQUIRE(in.liveCount() > 0);
        bool anyDodge = false;
        for (const Obstacle* o : liveItems(in)) {
            const ObstacleSpec& s = in.specOf(*o);
            INFO(s.asset->name);
            CHECK(s.context != ObstacleContext::Outdoor);
            anyDodge = anyDodge || s.cellKind == CellKind::Dodge;
        }
        CHECK(anyDodge);
    }
    SECTION("the stairs: no piece on the ramp or the cell either side of it, pieces on the top") {
        const ChunkPrefab stairs = loadResolved(assets.kit, "stairs");
        REQUIRE(stairs.exitY != 0.0F);
        REQUIRE(stairs.rampLength > 0.0F);
        // Ramp cells in metres from the entry: [-rampZ, -rampZ + rampLength], plus the margin.
        const float from = -stairs.rampZ - static_cast<float>(ObstacleField::kRampMargin);
        const float to =
            -stairs.rampZ + stairs.rampLength + static_cast<float>(ObstacleField::kRampMargin);
        ObstacleField field = assets.field(4);
        std::vector<PlacedChunk> slots = run(stairs, 9);
        for (std::size_t i = 1; i < slots.size(); ++i) {
            slots[i].baseY = slots[i - 1].baseY + stairs.exitY; // each flight starts higher
        }
        field.fill(slots, 8.0F, 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        bool onTop = false;
        for (const Obstacle* o : liveItems(field)) {
            const auto m = static_cast<float>(o->metre);
            INFO("metre " << o->metre);
            CHECK((m + 1.0F <= from || m >= to));
            onTop = onTop || m >= to;
        }
        CHECK(onTop);
        // And each piece stands on the floor of its own slot, raised flight by flight.
        for (const Obstacle* o : liveItems(field)) {
            const PlacedChunk* slot = nullptr;
            for (const PlacedChunk& s : slots) {
                if (s.contains(o->position.z)) {
                    slot = &s;
                }
            }
            REQUIRE(slot != nullptr);
            CHECK(o->position.y == slot->floorAt(o->position.z));
        }
    }
}

TEST_CASE("ObstacleField::fill is replayable, idempotent and frontier-driven",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    std::vector<PlacedChunk> slots = run(straight, 9);

    SECTION("the same seed lays the same field, another seed a different one") {
        const auto snapshot = [&](std::uint32_t seed) {
            ObstacleField field = assets.field(seed);
            field.fill(slots, 8.0F, 0.5F, 0.5F);
            std::vector<Obstacle> out;
            for (const Obstacle* o : liveItems(field)) {
                out.push_back(*o);
            }
            return out;
        };
        const std::vector<Obstacle> a = snapshot(42);
        const std::vector<Obstacle> b = snapshot(42);
        REQUIRE(a.size() == b.size());
        REQUIRE_FALSE(a.empty());
        for (std::size_t i = 0; i < a.size(); ++i) {
            CHECK(a[i].position == b[i].position);
            CHECK(a[i].spec == b[i].spec);
        }
        bool anyDifferent = false;
        for (std::uint32_t seed = 1; seed < 6 && !anyDifferent; ++seed) {
            const std::vector<Obstacle> c = snapshot(seed);
            anyDifferent = c.size() != a.size();
            for (std::size_t i = 0; !anyDifferent && i < c.size(); ++i) {
                anyDifferent = c[i].position != a[i].position || c[i].spec != a[i].spec;
            }
        }
        CHECK(anyDifferent);
    }
    SECTION("reset with the seed replays; the constructor seeds the same way") {
        ObstacleField fresh = assets.field(9);
        fresh.fill(slots, 8.0F, 0.5F, 0.5F);
        ObstacleField again = assets.field(1);
        again.fill(slots, 8.0F, 0.5F, 0.5F); // some other run first
        again.reset(9);
        CHECK(again.liveCount() == 0);
        again.fill(slots, 8.0F, 0.5F, 0.5F);
        const std::vector<const Obstacle*> a = liveItems(fresh);
        const std::vector<const Obstacle*> b = liveItems(again);
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            CHECK(a[i]->position == b[i]->position);
        }
    }
    SECTION("calling again with the same slots adds nothing; a recycled slot is filled") {
        ObstacleField field = assets.field(6);
        field.fill(slots, 8.0F, 0.5F, 1.0F);
        const std::size_t once = field.liveCount();
        REQUIRE(once > 0);
        field.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(field.liveCount() == once);
        slots[0] = slotEndingAt(straight, slots.back().zStart); // to the front
        field.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(field.liveCount() > once);
        const std::size_t afterFront = field.liveCount();
        slots[0] = slotEndingAt(straight, 0.0F); // "behind" the frontier: ignored
        field.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(field.liveCount() == afterFront);
    }
    SECTION("the gap carries across slots whatever order the slots come in") {
        // The same nine slots in ring order after a wrap: the two newest at the ends of the
        // span. Filled nearest first, so the first piece of the farther slot keeps its distance.
        std::vector<PlacedChunk> ring = slots;
        std::ranges::rotate(ring, ring.begin() + 4);
        ObstacleField field = assets.field(6);
        field.fill(ring, 8.0F, 0.0F, 1.0F);
        const std::vector<const Obstacle*> live = liveItems(field);
        REQUIRE(live.size() > 2);
        for (std::size_t i = 0; i + 1 < live.size(); ++i) {
            CHECK(live[i]->position.z - live[i + 1]->position.z >= 8.0F);
        }
        // And the same layout as the slots in z order.
        ObstacleField ordered = assets.field(6);
        ordered.fill(slots, 8.0F, 0.0F, 1.0F);
        const std::vector<const Obstacle*> expected = liveItems(ordered);
        REQUIRE(expected.size() == live.size());
        for (std::size_t i = 0; i < live.size(); ++i) {
            CHECK(live[i]->position == expected[i]->position);
        }
    }
    SECTION("a slot without a prefab is skipped") {
        ObstacleField field = assets.field(6);
        const std::array<PlacedChunk, 1> empty{PlacedChunk{.zStart = -200.0F, .prefab = nullptr}};
        field.fill(empty, 8.0F, 0.5F, 1.0F);
        CHECK(field.liveCount() == 0);
        field.fill(slots, 8.0F, 0.5F, 1.0F);
        CHECK(field.liveCount() > 0);
    }
}

// ------------------------------------------------------------------ hit, tick, occupancy
TEST_CASE("ObstacleField::hit and tick: the cached box is what kills, the margin is what retires",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(7);
    field.fill(slots, 8.0F, 1.0F, 1.0F);
    const std::vector<const Obstacle*> live = liveItems(field);
    REQUIRE_FALSE(live.empty());
    const Obstacle first = *live.front();
    const game::Aabb firstBox = first.box;

    SECTION("a player box inside the obstacle hits it; just past its faces does not") {
        game::Player player;
        player.moveForward(-(firstBox.max.z + (0.5F * game::Player::kSize.z) - 0.05F));
        // The player is in lane 0; move the test box to the obstacle's lane instead.
        game::Aabb box = player.box();
        const float dx = first.position.x - (0.5F * (box.min.x + box.max.x));
        box.min.x += dx;
        box.max.x += dx;
        const Obstacle* hit = field.hit(box);
        REQUIRE(hit != nullptr);
        CHECK(hit->position == first.position);
        game::Aabb before = box;
        before.min.z += 0.1F; // the front face now 5 cm short of the obstacle
        before.max.z += 0.1F;
        CHECK(field.hit(before) == nullptr);
        game::Aabb beside = box;
        beside.min.x += 2.0F; // the next lane over
        beside.max.x += 2.0F;
        CHECK((field.hit(beside) == nullptr || field.hit(beside)->position.x != first.position.x));
        game::Aabb above = box;
        above.min.y = firstBox.max.y + 0.01F; // a jump that clears the top
        above.max.y = above.min.y + game::Player::kSize.y;
        CHECK(field.hit(above) == nullptr);
    }
    SECTION("a dead pool entry never hits, and a wide box hits the nearest live one first") {
        const game::Aabb everything{.min = math::Vec3(-10.0F, -10.0F, -200.0F),
                                    .max = math::Vec3(10.0F, 10.0F, 10.0F)};
        CHECK(field.hit(everything) != nullptr);
        field.reset(7);
        CHECK(field.hit(everything) == nullptr);
    }
    SECTION("tick retires an obstacle once its far face is kRecycleMargin behind the player") {
        const std::size_t all = field.liveCount();
        field.tick(0.0F); // the player at the start line: nothing behind it
        CHECK(field.liveCount() == all);
        field.tick(firstBox.min.z - game::Track::kRecycleMargin + 0.01F);
        CHECK(field.liveCount() == all); // 1 cm short of the margin
        field.tick(firstBox.min.z - game::Track::kRecycleMargin - 0.01F);
        CHECK(field.liveCount() == all - 1);
        field.tick(-1000.0F);
        CHECK(field.liveCount() == 0);
    }
}

TEST_CASE("ObstacleField::occupancyOf is the grid the live pieces mark, per slot",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(11);
    field.fill(slots, 8.0F, 1.0F, 1.0F);
    REQUIRE(field.liveCount() > 0);

    SECTION("every cell a piece covers reads its class, every other cell is Free") {
        for (const PlacedChunk& slot : slots) {
            const LaneOccupancy grid = field.occupancyOf(slot);
            CHECK(grid.zEnd() == slot.zEnd());
            std::array<std::array<CellKind, LaneOccupancy::kMeters>, 3> expected{};
            for (const Obstacle* o : liveItems(field)) {
                if (o->slotZEnd != slot.zEnd()) {
                    continue;
                }
                const ObstacleSpec& s = field.specOf(*o);
                const int laneCount = s.lanes;
                for (int i = 0; i < laneCount; ++i) {
                    const auto row =
                        static_cast<std::size_t>(o->lane + 1) + static_cast<std::size_t>(i);
                    expected[row][o->metre] = s.cellKind;
                }
            }
            for (int lane = -1; lane <= 1; ++lane) {
                for (std::size_t m = 0; m < LaneOccupancy::kMeters; ++m) {
                    INFO("slot ending at " << slot.zEnd() << " lane " << lane << " metre " << m);
                    CHECK(grid.at(lane, m) == expected[static_cast<std::size_t>(lane + 1)][m]);
                }
            }
        }
    }
    SECTION("the slots inside the opening are all free, and so is a slot nothing was spawned in") {
        CHECK(field.occupancyOf(slots[0]).allFree());
        CHECK(field.occupancyOf(slots[1]).allFree());
        const PlacedChunk distant = slotEndingAt(straight, -500.0F);
        CHECK(field.occupancyOf(distant).allFree());
    }
    SECTION("retired pieces leave the grid") {
        field.tick(-1000.0F);
        for (const PlacedChunk& slot : slots) {
            CHECK(field.occupancyOf(slot).allFree());
        }
    }
}

// ------------------------------------------------------------------ pool and allocation
TEST_CASE("ObstacleField: a long walk never overflows the pool, keeps spawning, allocates nothing",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const ChunkPrefab corridor = loadResolved(assets.kit, "narrow_corridor");
    const ChunkPrefab stairs = loadResolved(assets.kit, "stairs");
    const std::array<const ChunkPrefab*, 3> prefabs{&straight, &corridor, &stairs};
    std::array<PlacedChunk, game::Track::kChunkCount> slots{};
    for (std::size_t i = 0; i < slots.size(); ++i) {
        slots[i] = PlacedChunk{.zStart = -static_cast<float>(i + 1) * ChunkPrefab::kLength,
                               .prefab = prefabs[i % 3]};
    }
    ObstacleField field = assets.field(5);
    field.fill(slots, 8.0F, 0.0F, 0.12F);

    std::size_t head = 0;
    float playerZ = 0.0F;
    std::size_t maxLive = 0;
    std::size_t spawnedSteps = 0;
    const std::size_t before = g_allocations;
    for (int step = 0; step < 2000; ++step) {
        playerZ -= ChunkPrefab::kLength;
        float front = 0.0F;
        for (const PlacedChunk& s : slots) {
            front = std::min(front, s.zStart);
        }
        slots[head].zStart = front - ChunkPrefab::kLength;
        slots[head].prefab = prefabs[static_cast<std::size_t>(step) % 3];
        head = (head + 1) % slots.size();
        const float distance = -playerZ;
        const float progress = std::min(distance / 600.0F, 1.0F);
        const std::size_t liveBefore = field.liveCount();
        field.fill(slots, 8.0F + (8.0F * progress), progress, 0.12F + (0.18F * progress));
        if (field.liveCount() > liveBefore) {
            ++spawnedSteps;
        }
        field.tick(playerZ);
        (void)field.hit(game::Aabb{.min = math::Vec3(-0.25F, 0.0F, playerZ - 0.2F),
                                   .max = math::Vec3(0.25F, 1.7F, playerZ + 0.2F)});
        maxLive = std::max(maxLive, field.liveCount());
        REQUIRE(field.liveCount() <= ObstacleField::kPoolSize);
    }
    CHECK(g_allocations == before);
    CHECK(maxLive > 0);
    CHECK(maxLive < ObstacleField::kPoolSize); // headroom at the curve's densities
    CHECK(spawnedSteps > 400);                 // patterns keep coming for the whole walk

    SECTION("a pool full of pieces stops spawning and nothing breaks") {
        ObstacleField crowded = assets.field(5);
        std::vector<PlacedChunk> many = run(straight, 9);
        for (int round = 0; round < 20; ++round) {
            for (PlacedChunk& s : many) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
            crowded.fill(many, 8.0F, 1.0F, 1.0F); // never ticked: the pool fills up
        }
        CHECK(crowded.liveCount() == ObstacleField::kPoolSize);
        for (const PlacedChunk& s : many) {
            (void)crowded.occupancyOf(s);
        }
        crowded.tick(-100000.0F);
        CHECK(crowded.liveCount() == 0);
    }
}
