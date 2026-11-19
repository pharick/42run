// M3.6: game::ObstacleField - the obstacle kinds resolved from the kit's `obstacle` lines, the
// pattern spawner on the lane grid (opening, gap, ramp margin, context), the pooled obstacles with
// their cached boxes, hit(), tick() and the occupancy the coin spawner reads. M3.7e: a pattern is
// rows of `.JD` cells from the tuning file (game/play/pattern.hpp), stamped as written, one lane
// per piece. The field is built from the kit and the pattern set alone: pure logic, no GL.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/play/player.hpp"
#include "game/play/run_shape.hpp"
#include "game/tuning.hpp"
#include "game/world/aabb.hpp"
#include "game/world/chunk.hpp"
#include "game/world/kit.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/track.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/game_assets.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Called without `assets::` in the cases: most of them hold an `Assets assets`.
using assets::kitPath;
using assets::shippedTuning;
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
// A player z behind every obstacle of a test: a tick() with it retires nothing.
constexpr float kPlayerBehind{1.0e6F};

// A pattern from its row tokens, as the tuning file writes them (near to far, lanes -1 0 +1).
game::Pattern pattern(std::initializer_list<std::string_view> rows, int weight = 1,
                      float difficulty = 0.0F, float gapSeconds = 1.0F) {
    game::Pattern out;
    for (const std::string_view row : rows) {
        REQUIRE(out.rowCount < game::kMaxPatternRows);
        REQUIRE(game::parsePatternRow(row, out.rows[out.rowCount]));
        ++out.rowCount;
    }
    out.weight = weight;
    out.difficulty = difficulty;
    out.gapSeconds = gapSeconds;
    return out;
}

// The shipped rhythm with exactly these patterns.
game::SpawnTuning tuningWith(std::initializer_list<game::Pattern> patterns) {
    game::SpawnTuning out{};
    for (const game::Pattern& p : patterns) {
        REQUIRE(out.patterns.count < game::kMaxPatterns);
        out.patterns.items[out.patterns.count++] = p;
    }
    return out;
}

// The real kit and the shipped pattern set: what Game::create hands the field. The rhythm is the
// struct default, so the tests do not move with a tuning experiment in the file.
struct Assets {
    Kit kit;
    game::SpawnTuning spawn{};

    Assets() : kit{assets::shippedKit()} {
        spawn.patterns = assets::shippedTuning().spawn.patterns;
        REQUIRE(spawn.patterns.count > 0);
    }

    // A field over the real kit; aborts instead of leaving an unchecked optional.
    [[nodiscard]] ObstacleField field(std::uint32_t seed, float maxJumpTop = kJumpTop) const {
        std::optional<ObstacleField> out = ObstacleField::create(kit, spawn, maxJumpTop, seed);
        if (!out) {
            std::abort();
        }
        return *out;
    }

    // The same field with another pattern set.
    [[nodiscard]] ObstacleField fieldWith(std::uint32_t seed,
                                          const game::SpawnTuning& tuning) const {
        ObstacleField out = field(seed);
        out.setTuning(tuning);
        return out;
    }
};

// The live pieces of `field` as rows: z -> kind per lane index. Free where nothing stands.
std::map<float, std::array<CellKind, 3>, std::greater<>> rowsOf(const ObstacleField& field) {
    std::map<float, std::array<CellKind, 3>, std::greater<>> out;
    for (const Obstacle& o : field.items()) {
        if (o.live) {
            out[o.position.z][game::laneIndex(o.lane)] = field.specOf(o).cellKind;
        }
    }
    return out;
}

// The shipped jump at `speed` m/s: the run the game hands fill().
constexpr game::RunShape runAt(float speed) {
    return {.speed = speed};
}

// RunShape's defaults say "the shipped game at its base speed": they must be what the tunings
// that feed it default to, since nothing else ties the two files.
static_assert(game::RunShape{}.speed == game::DifficultyTuning{}.baseSpeed);
static_assert(game::RunShape{}.jumpHeight == game::PlayerTuning{}.jumpHeight);
static_assert(game::RunShape{}.jumpDuration == game::PlayerTuning{}.jumpDuration);
static_assert(game::RunShape{}.laneEase == game::PlayerTuning{}.laneEase);

// A shipped chunk file resolved against the kit, like ChunkLibrary::resolveAssets does it.
ChunkPrefab loadResolved(const Kit& kit, std::string_view chunkName) {
    return assets::resolvedChunk(assets::chunkPath(chunkName), kit);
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
    // Nearest the start line first, the order a runner meets them; row mates by lane, so the
    // order is the same on every standard library.
    std::ranges::sort(out, [](const Obstacle* a, const Obstacle* b) {
        return a->position.z != b->position.z ? a->position.z > b->position.z : a->lane < b->lane;
    });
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

// ------------------------------------------------------------------ patterns
TEST_CASE("Pattern rows: parse, passable lane, nothing placed, glyphs", "[game][obstacles]") {
    STATIC_CHECK(game::kMaxPatternRows == 8);
    STATIC_CHECK(game::kMaxPatterns == 16);
    STATIC_CHECK(std::is_trivially_copyable_v<game::SpawnTuning>);

    SECTION("a row is three of . j J D for lanes -1 0 +1") {
        game::PatternRow row{};
        REQUIRE(game::parsePatternRow("DJ.", row));
        CHECK(row[game::laneIndex(-1)] == CellKind::Dodge);
        CHECK(row[game::laneIndex(0)] == CellKind::Hurdle);
        CHECK(row[game::laneIndex(1)] == CellKind::Free);
        REQUIRE(game::parsePatternRow("...", row));
        CHECK(row == game::PatternRow{CellKind::Free, CellKind::Free, CellKind::Free});
    }
    SECTION("j is a hop and J a hurdle (M3.12): the case of the letter is the class") {
        game::PatternRow row{};
        REQUIRE(game::parsePatternRow("jJj", row));
        CHECK(row == game::PatternRow{CellKind::Hop, CellKind::Hurdle, CellKind::Hop});
        REQUIRE(game::parsePatternRow("DjD", row));
        CHECK(row == game::PatternRow{CellKind::Dodge, CellKind::Hop, CellKind::Dodge});
    }
    SECTION("anything else is refused and leaves the row alone") {
        game::PatternRow row{CellKind::Hurdle, CellKind::Hop, CellKind::Hurdle};
        const game::PatternRow before = row;
        // A lower-case d is no kind: only the jump letter has two cases.
        for (const std::string_view bad :
             {"", "D", "DJ", "DJDD", "DXD", "djd", "D J", "0.0", "jj", "hhh", "JjJj"}) {
            INFO("'" << bad << "'");
            CHECK_FALSE(game::parsePatternRow(bad, row));
            CHECK(row == before);
        }
    }
    SECTION("hasPassableLane: some lane is Free, Hop or Hurdle in every row") {
        CHECK(game::hasPassableLane(pattern({"DJD"})));
        CHECK(game::hasPassableLane(pattern({"DjD"})));
        CHECK(game::hasPassableLane(pattern({"D.D", "...", ".J."})));
        // One lane may hold a hop in one row and a hurdle in the next: both are jumped.
        CHECK(game::hasPassableLane(pattern({"DjD", "DJD", "D.D"})));
    }
    SECTION("hasPassableLane: a lane blocked in any row is not a line through") {
        CHECK_FALSE(game::hasPassableLane(pattern({"D..", ".D.", "..D"}))); // a diagonal
        CHECK_FALSE(game::hasPassableLane(pattern({"DD.", "D.D", ".DD"})));
        CHECK_FALSE(game::hasPassableLane(pattern({"DDD"})));
        CHECK(game::hasPassableLane(pattern({"DDJ"})));
        CHECK(game::hasPassableLane(pattern({"DDj"})));
    }
    SECTION("placesNothing: every cell Free") {
        CHECK(game::placesNothing(pattern({"...", "..."})));
        CHECK_FALSE(game::placesNothing(pattern({"...", "..J"})));
        CHECK_FALSE(game::placesNothing(pattern({"...", "j.."})));
    }
    SECTION("cellGlyph is the inverse of the row characters") {
        CHECK(game::cellGlyph(CellKind::Free) == '.');
        CHECK(game::cellGlyph(CellKind::Hop) == 'j');
        CHECK(game::cellGlyph(CellKind::Hurdle) == 'J');
        CHECK(game::cellGlyph(CellKind::Dodge) == 'D');
        // Round trip: every row the parser takes prints back as itself.
        for (const std::string_view text : {"...", "jJD", "DjD", "J.j"}) {
            game::PatternRow row{};
            REQUIRE(game::parsePatternRow(text, row));
            std::string printed;
            for (const CellKind kind : row) {
                printed += game::cellGlyph(kind);
            }
            CHECK(printed == text);
        }
    }
    SECTION("isJumpable: the two kinds a jump clears") {
        STATIC_CHECK_FALSE(game::isJumpable(CellKind::Free));
        STATIC_CHECK(game::isJumpable(CellKind::Hop));
        STATIC_CHECK(game::isJumpable(CellKind::Hurdle));
        STATIC_CHECK_FALSE(game::isJumpable(CellKind::Dodge));
    }
}

TEST_CASE("ObstacleField::fits: the J and D cells need Free plan cells inside the slot",
          "[game][obstacles]") {
    LaneOccupancy plan(-24.0F);
    plan.mark(0, 5, CellKind::Dodge); // a ramp mark or an earlier piece

    SECTION("free cells: yes; the marked cell under a piece: no; under a . cell: fine") {
        CHECK(ObstacleField::fits(pattern({"DJD"}), 4, plan));
        CHECK_FALSE(ObstacleField::fits(pattern({"DJD"}), 5, plan));
        CHECK(ObstacleField::fits(pattern({"D.D"}), 5, plan));
        CHECK_FALSE(ObstacleField::fits(pattern({"D..", ".J."}), 4, plan)); // row 2 hits cell 5
    }
    SECTION("the last row must be inside the slot: no stamp crosses into the next one") {
        CHECK(ObstacleField::fits(pattern({".J."}), LaneOccupancy::kCells - 1, plan));
        CHECK_FALSE(ObstacleField::fits(pattern({".J."}), LaneOccupancy::kCells, plan));
        CHECK(ObstacleField::fits(pattern({".J.", ".J.", ".J."}), LaneOccupancy::kCells - 3, plan));
        CHECK_FALSE(
            ObstacleField::fits(pattern({".J.", ".J.", ".J."}), LaneOccupancy::kCells - 2, plan));
    }
    SECTION("a pattern without rows never fits") {
        CHECK_FALSE(ObstacleField::fits(game::Pattern{}, 0, plan));
    }
}

// ------------------------------------------------------------------ create
TEST_CASE("ObstacleField::create resolves the kit's obstacle lines into classified specs",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ObstacleField field = assets.field(1);

    SECTION("twelve kinds, in kit order, each pointing at its kit asset and its mesh") {
        REQUIRE(field.specs().size() == 12);
        REQUIRE(field.specs().size() == assets.kit.obstacles().size());
        for (std::size_t i = 0; i < field.specs().size(); ++i) {
            const ObstacleSpec& s = field.specs()[i];
            const game::KitObstacle& ko = assets.kit.obstacles()[i];
            INFO(ko.asset);
            REQUIRE(s.asset != nullptr);
            CHECK(s.asset == assets.kit.find(ko.asset));
            CHECK(s.asset->collider == game::ColliderKind::Box);
            CHECK(s.context == ko.context);
            // The mesh to draw is the asset's own: its position in the kit.
            CHECK(&assets.kit.assets()[s.asset->index] == s.asset);
        }
    }
    SECTION("the class comes from the box top: against maxJumpTop, then against kHopMaxTop") {
        STATIC_CHECK(ObstacleField::kHopMaxTop == 0.75F); // between the 0.5 m and 1.0 m bands
        for (const ObstacleSpec& s : field.specs()) {
            INFO(s.asset->name << " top " << s.asset->boundsMax.y);
            const float top = s.asset->boundsMax.y;
            CellKind expected = CellKind::Dodge;
            if (top <= kJumpTop) {
                expected = top <= ObstacleField::kHopMaxTop ? CellKind::Hop : CellKind::Hurdle;
            }
            CHECK(s.cellKind == expected);
        }
        // The stock kit (M3.9 bands) under a 1.25 m jump with 0.2 m of clearance: 0.5 m tops
        // are hops, 1.0 m tops hurdles, 1.8 m and taller dodges.
        std::map<CellKind, std::set<std::string>> byKind;
        for (const ObstacleSpec& s : field.specs()) {
            byKind[s.cellKind].insert(s.asset->name);
        }
        CHECK(byKind[CellKind::Hop] == std::set<std::string>{"box", "cone_bar", "poufs"});
        CHECK(byKind[CellKind::Hurdle] ==
              std::set<std::string>{"barricade", "barrier", "crate", "turnstile"});
        CHECK(byKind[CellKind::Dodge] == std::set<std::string>{"banner_stand", "box_stack",
                                                               "chair_stack", "kiosk",
                                                               "menu_board"});
        CHECK(byKind[CellKind::Free].empty());                // no obstacle is "nothing"
        CHECK(specNamed(field, "low_bar") == nullptr);        // scenery since M3.7e
        CHECK(specNamed(field, "fallen_monitor") == nullptr); // scenery since M3.9
        CHECK(specNamed(field, "speed_gate") == nullptr);     // the turnstile's scenery twin
    }
    SECTION("a lower jump reclassifies: with a 0.5 m ceiling only the hops stay jumpable") {
        const ObstacleField low = assets.field(1, 0.5F);
        std::size_t hops = 0;
        for (const ObstacleSpec& s : low.specs()) {
            hops += s.cellKind == CellKind::Hop ? 1 : 0;
            CHECK(s.cellKind != CellKind::Hurdle); // nothing between 0.5 m and the ceiling
            CHECK((s.cellKind == CellKind::Dodge || s.asset->boundsMax.y <= 0.5F));
        }
        CHECK(hops == 3);
    }
    SECTION("a jump under the hop height: a piece nobody can clear is a Dodge, never a Hop") {
        // The 0.5 m parcels sit under kHopMaxTop, but a 0.4 m jump does not clear them. Testing
        // the hop height first would hand the spawner a hop that ends the run.
        TempDir tmp;
        Kit low;
        REQUIRE(assets::loadKit(low, tmp.write("low.txt",
                                               "asset step models/step.obj 12 -0.5 0 -0.3 "
                                               "0.5 0.3 0.3 box\n"
                                               "obstacle step any\n"
                                               "asset parcel models/parcel.obj 12 -0.35 0 -0.3 "
                                               "0.35 0.5 0.3 box\n"
                                               "obstacle parcel any\n")));
        const std::optional<ObstacleField> made =
            ObstacleField::create(low, game::SpawnTuning{}, 0.4F, 1);
        REQUIRE(made.has_value());
        const ObstacleField tiny = made.value_or(field);
        REQUIRE(tiny.specs().size() == 2);
        CHECK(tiny.specs()[0].cellKind == CellKind::Hop);   // 0.3 m: under the 0.4 m jump
        CHECK(tiny.specs()[1].cellKind == CellKind::Dodge); // 0.5 m: over it
    }
    SECTION("a higher jump turns a Dodge into a Hurdle, never into a Hop") {
        const ObstacleField high = assets.field(1, 1.9F);
        for (const ObstacleSpec& s : high.specs()) {
            INFO(s.asset->name << " top " << s.asset->boundsMax.y);
            CHECK((s.cellKind == CellKind::Hop) == (s.asset->boundsMax.y <= 0.75F));
        }
        REQUIRE(specNamed(high, "box_stack") != nullptr);
        CHECK(specNamed(high, "box_stack")->cellKind == CellKind::Hurdle); // 1.8 m, was a Dodge
        REQUIRE(specNamed(high, "banner_stand") != nullptr);
        CHECK(specNamed(high, "banner_stand")->cellKind == CellKind::Dodge); // 2.0 m
    }
    SECTION("both contexts have a hop, a hurdle and a dodge (M3.10: menu_board outdoors)") {
        for (const ObstacleContext where : {ObstacleContext::Indoor, ObstacleContext::Outdoor}) {
            std::set<CellKind> kinds;
            for (const ObstacleSpec& s : field.specs()) {
                if (s.context == ObstacleContext::Any || s.context == where) {
                    kinds.insert(s.cellKind);
                }
            }
            CHECK(kinds == std::set<CellKind>{CellKind::Hop, CellKind::Hurdle, CellKind::Dodge});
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
        REQUIRE(assets::loadKit(bare, tmp.write("bare.txt",
                                                "asset crate models/crate.obj 156 -0.51 0 -0.51 "
                                                "0.51 1 0.51 box\n")));
        CHECK_FALSE(ObstacleField::create(bare, game::SpawnTuning{}, kJumpTop, 1).has_value());
        CHECK(capture.str().find("jump") != std::string::npos);
    }
    SECTION("one kind of each class is enough, and no model file is ever opened") {
        // Neither OBJ exists: the field reads the kit's bounds, never the meshes.
        const TempDir tmp;
        Kit twoKinds;
        REQUIRE(assets::loadKit(
            twoKinds, tmp.write("two_kinds.txt",
                                "asset crate models/crate.obj 156 -0.51 0 -0.51 0.51 1 0.51 box\n"
                                "obstacle crate any\n"
                                "asset tower models/tower.obj 12 -0.5 0 -0.5 0.5 2 0.5 box\n"
                                "obstacle tower any\n")));
        const std::optional<ObstacleField> field =
            ObstacleField::create(twoKinds, game::SpawnTuning{}, kJumpTop, 1);
        CHECK(capture.str().empty());
        REQUIRE(field.has_value());
        if (field) {
            REQUIRE(field->specs().size() == 2);
            CHECK(field->specs()[0].cellKind == game::CellKind::Hurdle); // 1 m: under the jump
            CHECK(field->specs()[1].cellKind == game::CellKind::Dodge);  // 2 m: over it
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
TEST_CASE("ObstacleField::gapCellsAfter: the pattern's seconds at speed, rounded up",
          "[game][obstacles]") {
    STATIC_CHECK(game::SpawnTuning{}.openingMeters == 30.0F);
    STATIC_CHECK(game::SpawnTuning{}.difficultyWindow == 0.4F);
    STATIC_CHECK(ObstacleField::kRampMargin == 1);

    const game::Pattern p = pattern({".J."}, 1, 0.0F, 0.6F);
    CHECK(ObstacleField::gapCellsAfter(p, 8.0F) == 5);   // 4.8 up
    CHECK(ObstacleField::gapCellsAfter(p, 16.0F) == 10); // 9.6 up
    CHECK(ObstacleField::gapCellsAfter(p, 10.0F) == 6);  // exactly 6
    CHECK(ObstacleField::gapCellsAfter(p, 0.0F) == 0);
    CHECK(ObstacleField::gapCellsAfter(p, -5.0F) == 0);
    CHECK(ObstacleField::gapCellsAfter(pattern({".J."}, 1, 0.0F, 0.0F), 16.0F) == 0);
    CHECK(ObstacleField::gapCellsAfter(pattern({".J."}, 1, 0.0F, 2.0F), 16.0F) == 32);
}

TEST_CASE("ObstacleField::setMaxJumpTop re-classifies every kind", "[game][obstacles][assets]") {
    const Assets assets;
    ObstacleField field = assets.field(1);
    const auto count = [&](CellKind kind) {
        std::size_t n = 0;
        for (const ObstacleSpec& s : field.specs()) {
            n += s.cellKind == kind ? 1 : 0;
        }
        return n;
    };
    const auto jumps = [&] { return count(CellKind::Hop) + count(CellKind::Hurdle); };
    const std::size_t shipped = jumps();
    const std::size_t shippedHops = count(CellKind::Hop);
    CHECK(shipped > 0);
    CHECK(shipped < field.specs().size());
    CHECK(shippedHops == 3);

    field.setMaxJumpTop(100.0F); // everything clears
    CHECK(jumps() == field.specs().size());
    CHECK(count(CellKind::Hop) == shippedHops); // a higher jump makes hurdles, never hops
    CHECK(count(CellKind::Dodge) == 0);
    field.setMaxJumpTop(0.6F); // between the bands: the hops clear, the hurdles do not
    CHECK(count(CellKind::Hop) == shippedHops);
    CHECK(count(CellKind::Hurdle) == 0);
    field.setMaxJumpTop(0.0F); // nothing does
    CHECK(jumps() == 0);
    CHECK(count(CellKind::Dodge) == field.specs().size());
    field.setMaxJumpTop(kJumpTop); // back to the shipped split
    CHECK(jumps() == shipped);
    CHECK(count(CellKind::Hop) == shippedHops);
    for (const ObstacleSpec& s : field.specs()) {
        INFO(s.asset->name);
        CHECK(game::isJumpable(s.cellKind) == (s.asset->boundsMax.y <= kJumpTop));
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
                     .cell = 4,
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
TEST_CASE("ObstacleField::fill puts every piece on the grid: lane, cell center, floor, box",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(3);
    field.fill(slots, runAt(8.0F), 1.0F, 1.0F); // full density, every pattern unlocked
    const std::vector<const Obstacle*> live = liveItems(field);
    REQUIRE(live.size() >= 6); // 78 m past the opening at one pattern per 8 to 13 cells

    for (const Obstacle* o : live) {
        const ObstacleSpec& spec = field.specOf(*o);
        INFO(spec.asset->name << " lane " << o->lane << " metre " << o->cell << " at z "
                              << o->position.z);
        // Inside a slot, at the center of its cell, on that slot's floor.
        const PlacedChunk* slot = nullptr;
        for (const PlacedChunk& s : slots) {
            if (s.contains(o->position.z)) {
                slot = &s;
            }
        }
        REQUIRE(slot != nullptr);
        CHECK(o->slotZEnd == slot->zEnd());
        CHECK(o->cell < LaneOccupancy::kCells);
        const LaneOccupancy grid(slot->zEnd());
        CHECK(o->position.z == grid.zOfCell(o->cell));
        CHECK(o->position.y == slot->floorAt(o->position.z));
        // x: on its lane center, and the lane exists.
        CHECK(game::isLane(o->lane));
        CHECK(o->position.x == game::laneX(o->lane));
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
    SECTION("solvable by construction: at every metre of every slot a lane is Free or Jump") {
        for (const PlacedChunk& slot : slots) {
            const LaneOccupancy grid = field.occupancyOf(slot);
            for (std::size_t m = 0; m < LaneOccupancy::kCells; ++m) {
                const bool open = grid.at(-1, m) != CellKind::Dodge ||
                                  grid.at(0, m) != CellKind::Dodge ||
                                  grid.at(1, m) != CellKind::Dodge;
                INFO("slot ending at " << slot.zEnd() << " metre " << m);
                CHECK(open);
            }
        }
    }
    SECTION("no two pieces share a cell") {
        std::set<std::pair<float, int>> cells; // (z, lane)
        for (const Obstacle* o : live) {
            CHECK(cells.insert({o->position.z, o->lane}).second);
        }
    }
    SECTION("the gap: a piece after another one is a pattern mate or past the gap") {
        // Two-row stamps with a one-second gap: walking down the track, consecutive pieces are
        // either mates (one metre apart) or at least gap + 1 = 9 metres apart at 8 m/s.
        const game::SpawnTuning two =
            tuningWith({pattern({".J.", "D.D"}, 1, 0.0F, 1.0F), pattern({"D.D"}, 1, 0.0F, 1.0F)});
        ObstacleField spaced = assets.fieldWith(3, two);
        spaced.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        const std::vector<const Obstacle*> pieces = liveItems(spaced);
        REQUIRE(pieces.size() > 6);
        const auto gap =
            static_cast<float>(ObstacleField::gapCellsAfter(two.patterns.items[0], 8.0F));
        REQUIRE(gap == 8.0F);
        for (std::size_t i = 0; i + 1 < pieces.size(); ++i) {
            const float d = pieces[i]->position.z - pieces[i + 1]->position.z;
            INFO("from z " << pieces[i]->position.z << " to " << pieces[i + 1]->position.z);
            CHECK((d <= 1.0F || d >= gap + 1.0F));
        }
    }
    SECTION("the gap is the stamp's own: gap 0 stamps back to back, a long gap spreads them") {
        ObstacleField tight = assets.fieldWith(5, tuningWith({pattern({".J."}, 1, 0.0F, 0.0F)}));
        tight.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        const std::vector<const Obstacle*> close = liveItems(tight);
        REQUIRE(close.size() > 20);
        bool adjacent = false;
        for (std::size_t i = 0; i + 1 < close.size(); ++i) {
            adjacent = adjacent || close[i]->position.z - close[i + 1]->position.z == 1.0F;
        }
        CHECK(adjacent);
        ObstacleField loose = assets.fieldWith(5, tuningWith({pattern({".J."}, 1, 0.0F, 2.0F)}));
        loose.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        const std::vector<const Obstacle*> spread = liveItems(loose);
        REQUIRE_FALSE(spread.empty());
        CHECK(spread.size() < close.size() / 4);
        for (std::size_t i = 0; i + 1 < spread.size(); ++i) {
            CHECK(spread[i]->position.z - spread[i + 1]->position.z >=
                  17.0F); // 16 free cells between
        }
    }
    SECTION("every shipped pattern shows up over a long run at the progress it is at home") {
        bool hopWall = false;    // DjD: three pieces at one z, a hop in the center
        bool hurdleWall = false; // DJD: the same with a hurdle
        bool corridor = false;   // D.D on three consecutive metres
        bool gate = false;       // D.D, then .J. four metres on
        const auto scan = [&](const ObstacleField& f) {
            const auto rows = rowsOf(f);
            const auto rowAt = [&](float z) {
                const auto it = rows.find(z);
                return it == rows.end() ? std::array<CellKind, 3>{} : it->second;
            };
            for (const auto& [z, row] : rows) {
                const bool pair = row[0] == CellKind::Dodge && row[2] == CellKind::Dodge;
                hopWall = hopWall || (pair && row[1] == CellKind::Hop);
                hurdleWall = hurdleWall || (pair && row[1] == CellKind::Hurdle);
                corridor = corridor || (pair && rowAt(z - 1.0F)[0] == CellKind::Dodge &&
                                        rowAt(z - 1.0F)[2] == CellKind::Dodge &&
                                        rowAt(z - 2.0F)[0] == CellKind::Dodge &&
                                        rowAt(z - 2.0F)[2] == CellKind::Dodge);
                gate = gate ||
                       (pair && row[1] == CellKind::Free && rowAt(z - 4.0F)[1] == CellKind::Hurdle);
            }
        };
        scan(field);
        // Nine slots is a small sample; walk further, cycling the progress through the middle
        // and the end of the ramp so each pattern gets rounds near its own difficulty: the hop
        // wall is at home at 0.4, the corridor at 0.6, the hurdle wall at 0.7, the gate at 0.8.
        ObstacleField more = assets.field(3);
        std::vector<PlacedChunk> ahead = slots;
        constexpr std::array<float, 3> kProgress{0.4F, 0.6F, 0.8F};
        for (int round = 0; round < 90 && !(hopWall && hurdleWall && corridor && gate); ++round) {
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
            more.fill(ahead, runAt(8.0F), kProgress[static_cast<std::size_t>(round) % 3], 1.0F);
            scan(more);
            more.tick(0.0F,
                      ahead.front().zStart - 1000.0F); // retire everything: keep the pool free
        }
        CHECK(hopWall);
        CHECK(hurdleWall);
        CHECK(corridor);
        CHECK(gate);
    }
}

TEST_CASE("ObstacleField::fill stamps the pattern rows as written", "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);

    SECTION("a hurdle wall: three pieces at one z, a hurdle in the center, Dodge outside") {
        ObstacleField field = assets.fieldWith(5, tuningWith({pattern({"DJD"})}));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        const auto rows = rowsOf(field);
        REQUIRE_FALSE(rows.empty());
        for (const auto& [z, row] : rows) {
            INFO("z " << z);
            CHECK(row ==
                  std::array<CellKind, 3>{CellKind::Dodge, CellKind::Hurdle, CellKind::Dodge});
        }
        CHECK(field.liveCount() == 3 * rows.size());
    }
    SECTION("a j cell only ever draws a hop, a J cell a hurdle (M3.12)") {
        // The kit's bands: hops top out at 0.5 m, hurdles at 1.0 m. Indoors and outdoors.
        const std::set<std::string> hops{"box", "cone_bar", "poufs"};
        const std::set<std::string> hurdles{"barricade", "barrier", "crate", "turnstile"};
        for (const std::string_view chunk : {"straight", "sky_walk"}) {
            const ChunkPrefab prefab = loadResolved(assets.kit, chunk);
            const std::vector<PlacedChunk> ring = run(prefab, 9);
            std::set<std::string> drawnHops;
            std::set<std::string> drawnHurdles;
            // Several seeds, so every kind of the class gets its turn.
            for (std::uint32_t seed = 1; seed <= 12; ++seed) {
                ObstacleField low = assets.fieldWith(seed, tuningWith({pattern({".j."})}));
                low.fill(ring, runAt(8.0F), 1.0F, 1.0F);
                REQUIRE(low.liveCount() > 0);
                for (const Obstacle* o : liveItems(low)) {
                    const ObstacleSpec& spec = low.specOf(*o);
                    INFO(chunk << ": " << spec.asset->name << " for a j cell");
                    CHECK(spec.cellKind == CellKind::Hop);
                    CHECK(hops.contains(spec.asset->name));
                    CHECK(spec.asset->boundsMax.y <= ObstacleField::kHopMaxTop);
                    drawnHops.insert(spec.asset->name);
                }
                ObstacleField tall = assets.fieldWith(seed, tuningWith({pattern({".J."})}));
                tall.fill(ring, runAt(8.0F), 1.0F, 1.0F);
                REQUIRE(tall.liveCount() > 0);
                for (const Obstacle* o : liveItems(tall)) {
                    const ObstacleSpec& spec = tall.specOf(*o);
                    INFO(chunk << ": " << spec.asset->name << " for a J cell");
                    CHECK(spec.cellKind == CellKind::Hurdle);
                    CHECK(hurdles.contains(spec.asset->name));
                    CHECK(spec.asset->boundsMax.y > ObstacleField::kHopMaxTop);
                    drawnHurdles.insert(spec.asset->name);
                }
            }
            // More than one kind of each class came up: the draw is over the class, not a pick.
            INFO(chunk);
            CHECK(drawnHops.size() >= 2);
            CHECK(drawnHurdles.size() >= 2);
        }
    }
    SECTION("a hop wall marks its center cell Hop: the grid keeps the class it was given") {
        ObstacleField field = assets.fieldWith(5, tuningWith({pattern({"DjD"})}));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        const auto rows = rowsOf(field);
        REQUIRE_FALSE(rows.empty());
        for (const auto& [z, row] : rows) {
            INFO("z " << z);
            CHECK(row == std::array<CellKind, 3>{CellKind::Dodge, CellKind::Hop, CellKind::Dodge});
        }
    }
    SECTION("a class the kit has no kind of: its cells are dropped, the rest of the row stays") {
        // A kit of one hurdle and one dodge, no hop: `j` finds nothing to draw.
        const TempDir tmp;
        Kit noHops;
        REQUIRE(assets::loadKit(
            noHops, tmp.write("no_hops.txt",
                              "asset crate models/crate.obj 156 -0.51 0 -0.3 0.51 1 0.3 box\n"
                              "obstacle crate any\n"
                              "asset tower models/tower.obj 12 -0.5 0 -0.3 0.5 2 0.3 box\n"
                              "obstacle tower any\n")));
        std::optional<ObstacleField> made =
            ObstacleField::create(noHops, tuningWith({pattern({"DjD"})}), kJumpTop, 5);
        REQUIRE(made.has_value());
        ObstacleField field = made.value_or(assets.field(5));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        for (const Obstacle* o : liveItems(field)) {
            CHECK(o->lane != 0); // the j cell in the center stayed empty
            CHECK(field.specOf(*o).cellKind == CellKind::Dodge);
        }
        CHECK(field.liveCount() % 2 == 0);
    }
    SECTION("rows land metre by metre, near to far, in the lanes written") {
        ObstacleField field = assets.fieldWith(5, tuningWith({pattern({"D..", ".J.", "..D"})}));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        const auto rows = rowsOf(field);
        REQUIRE(rows.size() >= 3);
        std::size_t stamps = 0;
        for (const auto& [z, row] : rows) {
            if (row[0] != CellKind::Dodge) {
                continue; // the second or third row of a stamp
            }
            INFO("stamp at z " << z);
            CHECK(row == std::array<CellKind, 3>{CellKind::Dodge, CellKind::Free, CellKind::Free});
            REQUIRE(rows.contains(z - 1.0F));
            REQUIRE(rows.contains(z - 2.0F));
            CHECK(rows.at(z - 1.0F) ==
                  std::array<CellKind, 3>{CellKind::Free, CellKind::Hurdle, CellKind::Free});
            CHECK(rows.at(z - 2.0F) ==
                  std::array<CellKind, 3>{CellKind::Free, CellKind::Free, CellKind::Dodge});
            ++stamps;
        }
        CHECK(stamps * 3 == rows.size());
        CHECK(field.liveCount() == rows.size());
    }
    SECTION("a pattern longer than the cells left in a slot is skipped, never cut") {
        ObstacleField field = assets.fieldWith(
            5, tuningWith({pattern({"D..", "D..", "D..", "D..", "D..", "D..", "D..", "D.."})}));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        for (const PlacedChunk& slot : slots) {
            std::size_t inSlot = 0;
            std::size_t firstMetre = LaneOccupancy::kCells;
            for (const Obstacle* o : liveItems(field)) {
                if (o->slotZEnd == slot.zEnd()) {
                    ++inSlot;
                    firstMetre = std::min(firstMetre, o->cell);
                }
            }
            INFO("slot ending at " << slot.zEnd());
            CHECK(inSlot % 8 == 0); // whole stamps only
            CHECK((inSlot == 0 || firstMetre + 8 <= LaneOccupancy::kCells));
        }
    }
    SECTION("an outdoor slot fills its Dodge cells with the outdoor dodge (M3.10)") {
        const ChunkPrefab bridge = loadResolved(assets.kit, "sky_walk");
        REQUIRE(ObstacleField::contextOf(bridge) == ObstacleContext::Outdoor);
        ObstacleField field = assets.fieldWith(5, tuningWith({pattern({"DJD"})}));
        field.fill(run(bridge, 9), runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        for (const Obstacle* o : liveItems(field)) {
            const ObstacleSpec& s = field.specOf(*o);
            INFO(s.asset->name << " in lane " << o->lane);
            CHECK(s.cellKind == (o->lane == 0 ? CellKind::Hurdle : CellKind::Dodge));
            CHECK(s.context != ObstacleContext::Indoor);
            if (s.cellKind == CellKind::Dodge) {
                CHECK(s.asset->name == "menu_board"); // the only outdoor dodge so far
            }
        }
        CHECK(field.liveCount() % 3 == 0); // whole rows: no cell dropped
    }
    SECTION("a cell with no kind of its class in the slot's context is dropped, the rest stays") {
        // The shipped kit has a dodge for every context since M3.10, so the rule needs a kit
        // without one: the real table minus the line that makes menu_board an obstacle.
        std::ifstream in(kitPath());
        std::string text;
        bool removed = false;
        for (std::string line; std::getline(in, line);) {
            if (line == "obstacle menu_board outdoor") {
                removed = true;
                continue;
            }
            text += line + "\n";
        }
        REQUIRE(removed);
        const TempDir tmp;
        Kit kit;
        REQUIRE(assets::loadKit(kit, tmp.write("kit.txt", text)));

        const ChunkPrefab bridge = loadResolved(kit, "sky_walk");
        REQUIRE(ObstacleField::contextOf(bridge) == ObstacleContext::Outdoor);
        std::optional<ObstacleField> created =
            ObstacleField::create(kit, tuningWith({pattern({"DJD"})}), kJumpTop, 5);
        REQUIRE(created.has_value());
        ObstacleField field = created.value_or(assets.field(5));
        field.fill(run(bridge, 9), runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        for (const Obstacle* o : liveItems(field)) {
            INFO(field.specOf(*o).asset->name << " in lane " << o->lane);
            CHECK(o->lane == 0); // the two D cells of each row found no outdoor dodge
            CHECK(field.specOf(*o).cellKind == CellKind::Hurdle);
            CHECK(field.specOf(*o).context != ObstacleContext::Indoor);
        }
    }
}

TEST_CASE("ObstacleField::fill draws the patterns by weight through the difficulty window",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);

    SECTION("weight 0 everywhere but one: only that pattern spawns") {
        ObstacleField field = assets.fieldWith(
            5, tuningWith({pattern({".J."}, 0), pattern({".D."}, 1), pattern({"D.D"}, 0)}));
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        const std::vector<const Obstacle*> live = liveItems(field);
        REQUIRE_FALSE(live.empty());
        for (const Obstacle* o : live) {
            CHECK(field.specOf(*o).cellKind == CellKind::Dodge);
            CHECK(o->lane == 0);
        }
    }
    SECTION("every weight 0, or no pattern at all: nothing spawns, whatever the density") {
        ObstacleField none = assets.fieldWith(5, tuningWith({pattern({".J."}, 0)}));
        none.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        CHECK(none.liveCount() == 0);
        ObstacleField empty = assets.fieldWith(5, game::SpawnTuning{});
        empty.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        CHECK(empty.liveCount() == 0);
    }
    SECTION("the window: a pattern far from the progress never comes up while one near it does") {
        // Window 0.4: at progress 0 a difficulty-1 pattern has weight 0, a difficulty-0.2 one 50%.
        const game::SpawnTuning mix =
            tuningWith({pattern({".J."}, 1, 0.2F), pattern({".D."}, 1, 1.0F)});
        ObstacleField start = assets.fieldWith(5, mix);
        start.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        REQUIRE(start.liveCount() > 0);
        for (const Obstacle* o : liveItems(start)) {
            CHECK(start.specOf(*o).cellKind == CellKind::Hurdle);
        }
        ObstacleField end = assets.fieldWith(5, mix);
        end.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(end.liveCount() > 0);
        for (const Obstacle* o : liveItems(end)) {
            CHECK(end.specOf(*o).cellKind == CellKind::Dodge);
        }
    }
    SECTION("between the two, both show up") {
        // 0.2 and 0.8 at progress 0.5: both 0.3 from home, a quarter of their weight each.
        const game::SpawnTuning mix =
            tuningWith({pattern({".J."}, 1, 0.2F), pattern({".D."}, 1, 0.8F)});
        ObstacleField middle = assets.fieldWith(5, mix);
        std::vector<PlacedChunk> ahead = slots;
        bool jump = false;
        bool dodge = false;
        for (int round = 0; round < 10 && !(jump && dodge); ++round) {
            middle.fill(ahead, runAt(8.0F), 0.5F, 1.0F);
            for (const Obstacle* o : liveItems(middle)) {
                jump = jump || middle.specOf(*o).cellKind == CellKind::Hurdle;
                dodge = dodge || middle.specOf(*o).cellKind == CellKind::Dodge;
            }
            middle.tick(0.0F, ahead.front().zStart - 1000.0F);
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
        }
        CHECK(jump);
        CHECK(dodge);
    }
    SECTION("a coverage hole falls back to the base weights instead of an empty field") {
        ObstacleField field = assets.fieldWith(5, tuningWith({pattern({".D."}, 1, 1.0F)}));
        field.fill(slots, runAt(8.0F), 0.0F, 1.0F); // nothing within 0.4 of progress 0
        REQUIRE(field.liveCount() > 0);
        for (const Obstacle* o : liveItems(field)) {
            CHECK(field.specOf(*o).cellKind == CellKind::Dodge);
        }
    }
    SECTION("the window width comes from the tuning") {
        // Window 0.4 would give the far pattern nothing at progress 0; window 1 leaves a tenth.
        game::SpawnTuning wide = tuningWith({pattern({".J."}, 1, 0.0F), pattern({".D."}, 1, 0.9F)});
        wide.difficultyWindow = 1.0F;
        ObstacleField field = assets.fieldWith(5, wide);
        std::vector<PlacedChunk> ahead = slots;
        bool jump = false;
        bool dodge = false;
        for (int round = 0; round < 20 && !(jump && dodge); ++round) {
            field.fill(ahead, runAt(8.0F), 0.0F, 1.0F);
            for (const Obstacle* o : liveItems(field)) {
                jump = jump || field.specOf(*o).cellKind == CellKind::Hurdle;
                dodge = dodge || field.specOf(*o).cellKind == CellKind::Dodge;
            }
            field.tick(0.0F, ahead.front().zStart - 1000.0F);
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
        }
        CHECK(jump);
        CHECK(dodge);
    }
    SECTION("the weights set the mix: a heavier pattern shows up more") {
        ObstacleField field =
            assets.fieldWith(5, tuningWith({pattern({".J."}, 90), pattern({".D."}, 10)}));
        std::vector<PlacedChunk> ahead = slots;
        std::size_t jumps = 0;
        std::size_t dodges = 0;
        for (int round = 0; round < 20; ++round) {
            field.fill(ahead, runAt(8.0F), 1.0F, 1.0F);
            for (const Obstacle* o : liveItems(field)) {
                (field.specOf(*o).cellKind == CellKind::Hurdle ? jumps : dodges) += 1;
            }
            field.tick(0.0F, ahead.front().zStart - 1000.0F);
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
        }
        CHECK(jumps > 4 * dodges);
        CHECK(dodges > 0);
    }
    SECTION("the same set given twice draws the same field") {
        ObstacleField a = assets.fieldWith(5, assets.spawn);
        a.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        ObstacleField b = assets.field(5);
        b.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        const std::vector<const Obstacle*> la = liveItems(a);
        const std::vector<const Obstacle*> lb = liveItems(b);
        REQUIRE(la.size() == lb.size());
        for (std::size_t i = 0; i < la.size(); ++i) {
            CHECK(la[i]->position == lb[i]->position);
            CHECK(la[i]->spec == lb[i]->spec);
        }
    }
}

TEST_CASE("ObstacleField::fill: density and progress gate what spawns",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);

    SECTION("density 0 spawns nothing, density 1 fills every candidate") {
        ObstacleField none = assets.field(5);
        none.fill(slots, runAt(8.0F), 0.5F, 0.0F);
        CHECK(none.liveCount() == 0);
        ObstacleField all = assets.field(5);
        all.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        CHECK(all.liveCount() > 0);
        // 78 m past the opening at one pattern per 8 to 11 cells: at least six patterns.
        CHECK(all.liveCount() >= 6);
    }
    SECTION("a mid density spawns fewer than full density") {
        ObstacleField some = assets.field(5);
        some.fill(slots, runAt(8.0F), 0.5F, 0.15F);
        ObstacleField all = assets.field(5);
        all.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        CHECK(some.liveCount() < all.liveCount());
    }
    SECTION("progress 0: the hard patterns stay away; singles and pairs fill the start") {
        ObstacleField field = assets.field(8);
        field.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        const auto rows = rowsOf(field);
        REQUIRE_FALSE(rows.empty());
        bool hop = false;
        for (const auto& [z, row] : rows) {
            INFO("z " << z);
            // M3.12: the run opens on hops. Every hurdle pattern is 0.4 or more up the ramp, a
            // full window away, so nothing 1.0 m high stands at the start line.
            for (const CellKind kind : row) {
                CHECK(kind != CellKind::Hurdle);
                hop = hop || kind == CellKind::Hop;
            }
            // No wall, split row or forced hop: a row never mixes a Dodge with a jumpable piece.
            const bool dodge = std::ranges::count(row, CellKind::Dodge) > 0;
            const bool jumpable = std::ranges::any_of(row, game::isJumpable);
            CHECK_FALSE((dodge && jumpable));
            const bool nextIsPair = rows.contains(z - 1.0F) &&
                                    rows.at(z - 1.0F)[0] == CellKind::Dodge &&
                                    rows.at(z - 1.0F)[2] == CellKind::Dodge;
            CHECK_FALSE((nextIsPair && row[0] == CellKind::Dodge)); // no corridor
        }
        CHECK(hop); // and hops there are
    }
    SECTION("past the ramp the hops are gone: hurdles, walls, the corridor and the gate") {
        ObstacleField field = assets.field(8);
        std::vector<PlacedChunk> ahead = slots;
        std::set<CellKind> seen;
        bool lonelyHop = false; // a row whose only pieces are hops: single_hop or hop_row
        for (int round = 0; round < 10; ++round) {
            field.fill(ahead, runAt(16.0F), 1.0F, 1.0F);
            for (const auto& [z, row] : rowsOf(field)) {
                seen.insert(row.begin(), row.end());
                lonelyHop = lonelyHop || (std::ranges::count(row, CellKind::Hop) > 0 &&
                                          std::ranges::count(row, CellKind::Dodge) == 0);
            }
            field.tick(0.0F, ahead.front().zStart - 1000.0F);
            for (PlacedChunk& s : ahead) {
                s.zStart -= ChunkPrefab::kLength * 9.0F;
            }
        }
        CHECK(seen.contains(CellKind::Hurdle));
        CHECK(seen.contains(CellKind::Dodge));
        CHECK_FALSE(lonelyHop); // a hop survives only beside two dodges, in a forced hop
    }
    SECTION("a faster run spreads the patterns out") {
        ObstacleField slow = assets.field(8);
        slow.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        ObstacleField fast = assets.field(8);
        fast.fill(slots, runAt(16.0F), 0.0F, 1.0F);
        CHECK(fast.liveCount() < slow.liveCount());
        // At 16 m/s every shipped gap is at least 0.5 s = 8 cells; pattern mates stay close.
        std::size_t longest = 0;
        std::size_t smallestGap = LaneOccupancy::kCells;
        for (std::size_t i = 0; i < assets.spawn.patterns.count; ++i) {
            const game::Pattern& p = assets.spawn.patterns.items[i];
            longest = std::max(longest, p.rowCount);
            smallestGap = std::min(smallestGap, ObstacleField::gapCellsAfter(p, 16.0F));
        }
        REQUIRE(smallestGap >= 8);
        const std::vector<const Obstacle*> live = liveItems(fast);
        for (std::size_t i = 0; i + 1 < live.size(); ++i) {
            const float d = live[i]->position.z - live[i + 1]->position.z;
            CHECK((d < static_cast<float>(longest) || d > static_cast<float>(smallestGap)));
        }
    }
}

TEST_CASE("The shipped pattern set keeps the rules it was built by", "[game][obstacles][assets]") {
    // assets/tuning.txt states them above the pattern lines. They are what keeps a fuller track
    // fair, so a new line that breaks one fails here and not in a player's hands.
    const Assets assets;
    const game::GameTuning tuning = shippedTuning();
    const game::PatternSet& set = assets.spawn.patterns;
    REQUIRE(set.count >= 10);

    SECTION("one decision solves a pattern: a lane with no Dodge and at most one jump") {
        // Rows are metres, so two timed moves inside one pattern would have half the time at
        // 16 m/s that they have at 8. The parser only asks for a lane without a Dodge.
        for (std::size_t i = 0; i < set.count; ++i) {
            const game::Pattern& p = set.items[i];
            bool solvable = false;
            for (std::size_t lane = 0; lane < game::kLaneCount; ++lane) {
                int jumps = 0;
                bool blocked = false;
                for (std::size_t r = 0; r < p.rowCount; ++r) {
                    blocked = blocked || p.rows[r][lane] == CellKind::Dodge;
                    jumps += game::isJumpable(p.rows[r][lane]) ? 1 : 0;
                }
                solvable = solvable || (!blocked && jumps <= 1);
            }
            INFO("pattern " << i);
            CHECK(solvable);
        }
    }
    SECTION("the gap leaves time for the next decision, more after a jump") {
        // The jump lasts jumpDuration and is centered on the piece, so the runner lands half of
        // it later; the next jump needs the rest of the gap. No jump: a reaction is enough.
        const float jump = tuning.player.jumpDuration;
        for (std::size_t i = 0; i < set.count; ++i) {
            const game::Pattern& p = set.items[i];
            bool jumps = false;
            for (std::size_t r = 0; r < p.rowCount; ++r) {
                jumps = jumps || std::ranges::any_of(p.rows[r], game::isJumpable);
            }
            INFO("pattern " << i << ", gap " << p.gapSeconds << " s");
            CHECK(p.gapSeconds >= (jumps ? jump : 0.45F));
            CHECK(p.gapSeconds <= 1.0F); // and the track does not go empty
        }
    }
    SECTION("the run opens on hops: no hurdle and no mixed row is at home below 0.4") {
        // With the 0.4 window, a pattern at 0.4 or more has no weight at the start line.
        REQUIRE(tuning.spawn.difficultyWindow == 0.4F);
        bool opener = false;
        for (std::size_t i = 0; i < set.count; ++i) {
            const game::Pattern& p = set.items[i];
            bool hurdle = false;
            bool mixed = false;
            for (std::size_t r = 0; r < p.rowCount; ++r) {
                const bool dodge = std::ranges::count(p.rows[r], CellKind::Dodge) > 0;
                hurdle = hurdle || std::ranges::count(p.rows[r], CellKind::Hurdle) > 0;
                mixed = mixed || (dodge && std::ranges::any_of(p.rows[r], game::isJumpable));
            }
            INFO("pattern " << i << " at difficulty " << p.difficulty);
            CHECK((p.difficulty >= 0.4F || !(hurdle || mixed)));
            opener = opener || p.difficulty == 0.0F;
        }
        CHECK(opener); // something is at full weight at the start line
    }
    SECTION("every stretch of the ramp has patterns in reach, and so does the endless end") {
        for (const float progress : {0.0F, 0.2F, 0.4F, 0.6F, 0.8F, 1.0F}) {
            int inReach = 0;
            for (std::size_t i = 0; i < set.count; ++i) {
                const game::Pattern& p = set.items[i];
                inReach += (p.weight > 0 &&
                            std::fabs(p.difficulty - progress) < tuning.spawn.difficultyWindow)
                               ? 1
                               : 0;
            }
            INFO("progress " << progress);
            CHECK(inReach >= 3);
        }
    }
    SECTION("the densest stretch never runs the pool dry") {
        // A full pool makes fill() stop, silently, with slots left empty. The file's own
        // density and speed along the ramp, a few seeds, many rings.
        const ChunkPrefab straight = loadResolved(assets.kit, "straight");
        std::size_t most = 0;
        for (const float progress : {0.0F, 0.5F, 1.0F}) {
            const float distance = progress * tuning.difficulty.rampDistance;
            for (std::uint32_t seed = 1; seed <= 5; ++seed) {
                ObstacleField field = assets.field(seed);
                std::vector<PlacedChunk> ahead = run(straight, 9);
                for (int round = 0; round < 20; ++round) {
                    field.fill(ahead, runAt(tuning.difficulty.speedAt(distance)), progress,
                               tuning.difficulty.densityAt(distance));
                    most = std::max(most, field.liveCount());
                    field.tick(0.0F, ahead.front().zStart - 1000.0F);
                    for (PlacedChunk& s : ahead) {
                        s.zStart -= ChunkPrefab::kLength * 9.0F;
                    }
                }
            }
        }
        INFO("most pieces alive in a ring of nine slots: " << most);
        CHECK(most > 12);                                // fuller than a piece per slot
        CHECK(most <= ObstacleField::kPoolSize * 3 / 4); // 33 of 64 when this was written
    }
}

TEST_CASE("ObstacleField::fill respects the slot's context and keeps off the ramp",
          "[game][obstacles][assets]") {
    const Assets assets;

    SECTION("an outdoor chunk never gets an indoor-only kind, an indoor one never a street kind") {
        const ChunkPrefab bridge = loadResolved(assets.kit, "sky_walk");
        const ChunkPrefab lab = loadResolved(assets.kit, "desk_area");
        REQUIRE(ObstacleField::contextOf(bridge) == ObstacleContext::Outdoor);
        REQUIRE(ObstacleField::contextOf(lab) == ObstacleContext::Indoor);
        ObstacleField out = assets.field(2);
        out.fill(run(bridge, 9), runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(out.liveCount() > 0);
        for (const Obstacle* o : liveItems(out)) {
            const ObstacleSpec& s = out.specOf(*o);
            INFO(s.asset->name);
            CHECK(s.context != ObstacleContext::Indoor);
        }
        ObstacleField in = assets.field(2);
        in.fill(run(lab, 9), runAt(8.0F), 1.0F, 1.0F);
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
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        REQUIRE(field.liveCount() > 0);
        bool onTop = false;
        for (const Obstacle* o : liveItems(field)) {
            const auto m = static_cast<float>(o->cell);
            INFO("metre " << o->cell);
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

// M3.8: a jump taken on a rising ramp starts from a lower floor and cannot clear what stands on
// the upper one. So past the top of a rising ramp the spawner leaves room for the takeoff.
TEST_CASE("ObstacleField::runUpCells: half a jump's length, rounded up", "[game][obstacles]") {
    using game::RunShape;
    CHECK(ObstacleField::runUpCells(runAt(8.0F)) == 3);  // 2.4 m
    CHECK(ObstacleField::runUpCells(runAt(16.0F)) == 5); // 4.8 m
    CHECK(ObstacleField::runUpCells(runAt(10.0F)) == 3); // 3.0 m: a whole number stays
    CHECK(ObstacleField::runUpCells(runAt(12.0F)) == 4); // 3.6 m
    // The jump's duration counts as the speed does.
    CHECK(ObstacleField::runUpCells(RunShape{.speed = 8.0F, .jumpDuration = 1.0F}) == 4);
    CHECK(ObstacleField::runUpCells(RunShape{.speed = 8.0F, .jumpDuration = 0.3F}) == 2);
    // Never under the margin a ramp has anyway, also for a run that stands still.
    CHECK(ObstacleField::runUpCells(runAt(0.0F)) == ObstacleField::kRampMargin);
    CHECK(ObstacleField::runUpCells(runAt(0.5F)) == ObstacleField::kRampMargin);
    CHECK(ObstacleField::runUpCells(runAt(-3.0F)) == ObstacleField::kRampMargin);
}

TEST_CASE("ObstacleField::fill: past the top of a rising ramp the takeoff is on level floor",
          "[game][obstacles][assets]") {
    const Assets assets;
    // Single pieces as dense as they go, so every cell a piece may stand in gets one in some
    // seed.
    const game::SpawnTuning dense = tuningWith({pattern({".J."}, 1, 0.0F, 0.0F)});
    const ChunkPrefab stairs = loadResolved(assets.kit, "stairs");
    const ChunkPrefab down = loadResolved(assets.kit, "stairs_down");
    REQUIRE(stairs.exitY > 0.0F);
    REQUIRE(down.exitY < 0.0F);

    // The cells of one slot of `prefab` that got a piece, over many seeds, at `speed`.
    const auto cellsUsed = [&](const ChunkPrefab& prefab, float speed) {
        std::set<std::size_t> used;
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            ObstacleField field = assets.fieldWith(seed, dense);
            std::vector<PlacedChunk> slots = run(prefab, 9);
            for (std::size_t i = 1; i < slots.size(); ++i) {
                slots[i].baseY = slots[i - 1].baseY + prefab.exitY;
            }
            field.fill(slots, runAt(speed), 1.0F, 1.0F);
            for (const Obstacle* o : liveItems(field)) {
                used.insert(o->cell);
            }
        }
        return used;
    };
    // In metres from the entry edge: where the ramp begins and where its top is.
    const auto top = [](const ChunkPrefab& prefab) {
        return static_cast<std::size_t>(std::ceil(-prefab.rampZ + prefab.rampLength));
    };
    const auto foot = [](const ChunkPrefab& prefab) {
        return static_cast<std::size_t>(std::floor(-prefab.rampZ));
    };

    SECTION("up the stairs at 8 m/s: three clear cells past the top, where it was one") {
        const std::set<std::size_t> used = cellsUsed(stairs, 8.0F);
        const std::size_t first = top(stairs) + ObstacleField::runUpCells(runAt(8.0F));
        REQUIRE(first == 9); // the top at 6 m, and 3 cells
        for (std::size_t m = foot(stairs) - ObstacleField::kRampMargin; m < first; ++m) {
            INFO("cell " << m);
            CHECK_FALSE(used.contains(m));
        }
        CHECK(used.contains(first)); // and no wider than that
        CHECK(used.contains(foot(stairs) - ObstacleField::kRampMargin - 1)); // before it: as ever
    }
    SECTION("at 16 m/s: five, the jump being twice as long") {
        const std::set<std::size_t> used = cellsUsed(stairs, 16.0F);
        const std::size_t first = top(stairs) + ObstacleField::runUpCells(runAt(16.0F));
        REQUIRE(first == 11);
        for (std::size_t m = foot(stairs) - ObstacleField::kRampMargin; m < first; ++m) {
            INFO("cell " << m);
            CHECK_FALSE(used.contains(m));
        }
        CHECK(used.contains(first));
    }
    SECTION("down the stairs the one cell is enough, at any speed: a jump has height to spare") {
        for (const float speed : {8.0F, 16.0F}) {
            const std::set<std::size_t> used = cellsUsed(down, speed);
            const std::size_t first = top(down) + ObstacleField::kRampMargin;
            CAPTURE(speed);
            for (std::size_t m = foot(down) - ObstacleField::kRampMargin; m < first; ++m) {
                INFO("cell " << m);
                CHECK_FALSE(used.contains(m));
            }
            CHECK(used.contains(first));
        }
    }
    SECTION("so a jump centered on any piece past a rising ramp starts and ends on its floor") {
        for (const float speed : {8.0F, 12.0F, 16.0F}) {
            CAPTURE(speed);
            const float half = 0.5F * speed * game::RunShape{}.jumpDuration;
            ObstacleField field = assets.fieldWith(5, dense);
            std::vector<PlacedChunk> slots = run(stairs, 9);
            for (std::size_t i = 1; i < slots.size(); ++i) {
                slots[i].baseY = slots[i - 1].baseY + stairs.exitY;
            }
            field.fill(slots, runAt(speed), 1.0F, 1.0F);
            int past = 0;
            for (const Obstacle* o : liveItems(field)) {
                const auto slot = std::ranges::find_if(
                    slots, [&](const PlacedChunk& s) { return s.contains(o->position.z); });
                REQUIRE(slot != slots.end());
                if (o->cell < top(stairs)) {
                    continue; // before the ramp: its jump lands on the way up, which is fine
                }
                ++past;
                // The takeoff is half a jump before the piece (+z is back toward the entry).
                INFO("cell " << o->cell);
                CHECK(slot->floorAt(o->position.z + half) == o->position.y);
            }
            CHECK(past > 0);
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
            field.fill(slots, runAt(8.0F), 0.5F, 0.5F);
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
        fresh.fill(slots, runAt(8.0F), 0.5F, 0.5F);
        ObstacleField again = assets.field(1);
        again.fill(slots, runAt(8.0F), 0.5F, 0.5F); // some other run first
        again.reset(9);
        CHECK(again.liveCount() == 0);
        again.fill(slots, runAt(8.0F), 0.5F, 0.5F);
        const std::vector<const Obstacle*> a = liveItems(fresh);
        const std::vector<const Obstacle*> b = liveItems(again);
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            CHECK(a[i]->position == b[i]->position);
        }
    }
    SECTION("calling again with the same slots adds nothing; a recycled slot is filled") {
        ObstacleField field = assets.field(6);
        field.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        const std::size_t once = field.liveCount();
        REQUIRE(once > 0);
        field.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        CHECK(field.liveCount() == once);
        slots[0] = slotEndingAt(straight, slots.back().zStart); // to the front
        field.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        CHECK(field.liveCount() > once);
        const std::size_t afterFront = field.liveCount();
        slots[0] = slotEndingAt(straight, 0.0F); // "behind" the frontier: ignored
        field.fill(slots, runAt(8.0F), 0.5F, 1.0F);
        CHECK(field.liveCount() == afterFront);
    }
    SECTION("the gap carries across slots whatever order the slots come in") {
        // The same nine slots in ring order after a wrap: the two newest at the ends of the
        // span. Filled nearest first, so the first piece of the farther slot keeps its distance.
        std::vector<PlacedChunk> ring = slots;
        std::ranges::rotate(ring, ring.begin() + 4);
        ObstacleField field = assets.field(6);
        field.fill(ring, runAt(8.0F), 0.0F, 1.0F);
        const std::vector<const Obstacle*> live = liveItems(field);
        REQUIRE(live.size() > 2);
        // Pattern mates within the longest pattern, else past the smallest gap at 8 m/s.
        std::size_t longest = 0;
        std::size_t smallestGap = LaneOccupancy::kCells;
        for (std::size_t i = 0; i < assets.spawn.patterns.count; ++i) {
            const game::Pattern& p = assets.spawn.patterns.items[i];
            longest = std::max(longest, p.rowCount);
            smallestGap = std::min(smallestGap, ObstacleField::gapCellsAfter(p, 8.0F));
        }
        for (std::size_t i = 0; i + 1 < live.size(); ++i) {
            const float d = live[i]->position.z - live[i + 1]->position.z;
            CHECK((d < static_cast<float>(longest) || d > static_cast<float>(smallestGap)));
        }
        // And the same layout as the slots in z order.
        ObstacleField ordered = assets.field(6);
        ordered.fill(slots, runAt(8.0F), 0.0F, 1.0F);
        const std::vector<const Obstacle*> expected = liveItems(ordered);
        REQUIRE(expected.size() == live.size());
        for (std::size_t i = 0; i < live.size(); ++i) {
            CHECK(live[i]->position == expected[i]->position);
        }
    }
    SECTION("a slot without a prefab is skipped") {
        ObstacleField field = assets.field(6);
        const std::array<PlacedChunk, 1> empty{PlacedChunk{.zStart = -200.0F, .prefab = nullptr}};
        field.fill(empty, runAt(8.0F), 0.5F, 1.0F);
        CHECK(field.liveCount() == 0);
        field.fill(slots, runAt(8.0F), 0.5F, 1.0F);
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
    field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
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
        // The nearest far face of all: row mates of different assets have different far faces,
        // so the first piece's box is not the measure. Everything within 2 cm of it goes together.
        float frontZ = -1.0e9F;
        for (const Obstacle* o : live) {
            frontZ = std::max(frontZ, o->box.min.z);
        }
        const auto atFront = static_cast<std::size_t>(std::ranges::count_if(
            live, [&](const Obstacle* o) { return o->box.min.z > frontZ - 0.02F; }));
        field.tick(0.0F, 0.0F); // the player at the start line: nothing behind it
        CHECK(field.liveCount() == all);
        field.tick(0.0F, frontZ - game::Track::kRecycleMargin + 0.01F);
        CHECK(field.liveCount() == all); // 1 cm short of the margin
        field.tick(0.0F, frontZ - game::Track::kRecycleMargin - 0.01F);
        CHECK(field.liveCount() == all - atFront);
        field.tick(0.0F, -1000.0F);
        CHECK(field.liveCount() == 0);
    }
}

// M4.24: an obstacle the player stumbled on is spent. It never hits again, and nothing else
// about it changes.
TEST_CASE("ObstacleField::spend: a spent obstacle no longer hits, and is otherwise as it was",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(7);
    field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
    const std::vector<const Obstacle*> live = liveItems(field);
    REQUIRE(live.size() >= 2);
    const Obstacle& first = *live[0];
    const Obstacle& second = *live[1];
    REQUIRE(field.hit(first.box) == &first);
    REQUIRE_FALSE(first.spent);
    const std::size_t count = field.liveCount();
    const auto slot = std::ranges::find_if(
        slots, [&](const PlacedChunk& s) { return s.zEnd() == first.slotZEnd; });
    REQUIRE(slot != slots.end());
    const game::LaneOccupancy before = field.occupancyOf(*slot);
    const auto sameGrid = [](const game::LaneOccupancy& a, const game::LaneOccupancy& b) {
        for (int lane = game::kMinLane; lane <= game::kMaxLane; ++lane) {
            for (std::size_t metre = 0; metre < game::LaneOccupancy::kCells; ++metre) {
                if (a.at(lane, metre) != b.at(lane, metre)) {
                    return false;
                }
            }
        }
        return true;
    };

    field.spend(first);

    SECTION("hit() passes it by, also for a box that is all inside it") {
        CHECK(first.spent);
        CHECK(field.hit(first.box) != &first);
        game::Aabb inside = first.box;
        inside.min = inside.min + math::Vec3(0.05F, 0.05F, 0.05F);
        inside.max = inside.max - math::Vec3(0.05F, 0.05F, 0.05F);
        CHECK(field.hit(inside) == nullptr);
    }
    SECTION("it stays live, where it was, and in the grid the coins read") {
        CHECK(first.live);
        CHECK(field.liveCount() == count);
        CHECK(first.position.z == Catch::Approx(before.zOfCell(first.cell)));
        CHECK(sameGrid(field.occupancyOf(*slot), before));
        CHECK(before.at(first.lane, first.cell) != game::CellKind::Free);
    }
    SECTION("the others still hit") {
        CHECK_FALSE(second.spent);
        CHECK(field.hit(second.box) != nullptr);
    }
    SECTION("an obstacle that is not the field's changes nothing") {
        const Obstacle stranger = second; // a copy: the same values, another address
        field.spend(stranger);
        CHECK_FALSE(second.spent);
        CHECK(field.hit(second.box) != nullptr);
    }
    SECTION("a reset and a new fill start with nothing spent and nothing fallen") {
        field.tick(1.0F, kPlayerBehind);
        REQUIRE(first.fallen == 1.0F);
        field.reset(7);
        field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
        for (const Obstacle* o : liveItems(field)) {
            CHECK_FALSE(o->spent);
            CHECK(o->fallen == 0.0F);
        }
        CHECK(field.hit(first.box) != nullptr);
    }
}

TEST_CASE("ObstacleField::settle and transformOf: a spent obstacle tips over its far bottom edge",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(7);
    field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
    const std::vector<const Obstacle*> live = liveItems(field);
    REQUIRE(live.size() >= 2);
    const Obstacle& first = *live[0];
    const Obstacle& second = *live[1];
    const float tip = ObstacleField::kTipTime;
    // Corners of the box, in the mesh's own space: the far bottom edge is the hinge.
    const math::Vec3 hinge(0.0F, 0.0F, first.box.min.z - first.position.z);
    const math::Vec3 nearTop(0.0F, first.box.max.y - first.position.y,
                             first.box.max.z - first.position.z);
    const auto placed = [&](math::Vec3 local) {
        return math::transformPoint(ObstacleField::transformOf(first), local);
    };

    SECTION("an obstacle that is not spent stands, however long settle() runs") {
        field.tick(10.0F, kPlayerBehind);
        CHECK(first.fallen == 0.0F);
        CHECK(placed(math::Vec3(0.0F, 0.0F, 0.0F)) == first.position);
        CHECK(placed(nearTop) == first.position + nearTop);
    }
    SECTION("a spent one falls flat in kTipTime, and only it") {
        field.spend(first);
        CHECK(first.fallen == 0.0F); // spending alone moves nothing
        field.tick(0.5F * tip, kPlayerBehind);
        CHECK(first.fallen == Catch::Approx(0.5F));
        field.tick(0.5F * tip, kPlayerBehind);
        CHECK(first.fallen == Catch::Approx(1.0F));
        field.tick(10.0F, kPlayerBehind);
        CHECK(first.fallen == 1.0F);
        CHECK(second.fallen == 0.0F);
    }
    SECTION("the hinge stays where it is while the rest turns") {
        field.spend(first);
        for (const float part : {0.25F, 0.5F, 0.75F, 1.0F}) {
            field.tick(0.25F * tip, kPlayerBehind);
            CAPTURE(part);
            const math::Vec3 at = placed(hinge);
            CHECK(at.x == Catch::Approx(first.position.x).margin(1e-5));
            CHECK(at.y == Catch::Approx(first.position.y).margin(1e-5));
            CHECK(at.z == Catch::Approx(first.position.z + hinge.z).margin(1e-5));
        }
    }
    SECTION("flat, what was the top lies ahead on the floor side, away from the player") {
        field.spend(first);
        field.tick(tip, kPlayerBehind);
        const float height = nearTop.y;
        const float depth = nearTop.z - hinge.z;
        const math::Vec3 at = placed(nearTop);
        // The near top corner was `height` up and `depth` back from the hinge; a quarter turn
        // toward -z puts it `depth` up and `height` ahead.
        CHECK(at.y == Catch::Approx(first.position.y + depth).margin(1e-4));
        CHECK(at.z == Catch::Approx(first.position.z + hinge.z - height).margin(1e-4));
        CHECK(at.x == Catch::Approx(first.position.x).margin(1e-5));
    }
    SECTION("it falls slowly at first: a quarter of the angle at half the time") {
        field.spend(first);
        field.tick(0.5F * tip, kPlayerBehind);
        // The up axis of the model has turned by 90 degrees times 0.5 squared.
        const math::Mat4 model = ObstacleField::transformOf(first);
        CHECK(model.at(1, 1) == Catch::Approx(std::cos(0.25F * 0.5F * math::kPi)).margin(1e-4));
        CHECK(model.at(2, 1) < 0.0F); // and it leans toward -z
    }
}

TEST_CASE("ObstacleField::occupancyOf is the grid the live pieces mark, per slot",
          "[game][obstacles][assets]") {
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const std::vector<PlacedChunk> slots = run(straight, 9);
    ObstacleField field = assets.field(11);
    field.fill(slots, runAt(8.0F), 1.0F, 1.0F);
    REQUIRE(field.liveCount() > 0);

    SECTION("every cell a piece covers reads its class, every other cell is Free") {
        for (const PlacedChunk& slot : slots) {
            const LaneOccupancy grid = field.occupancyOf(slot);
            CHECK(grid.zEnd() == slot.zEnd());
            std::array<std::array<CellKind, LaneOccupancy::kCells>, 3> expected{};
            for (const Obstacle* o : liveItems(field)) {
                if (o->slotZEnd != slot.zEnd()) {
                    continue;
                }
                expected[game::laneIndex(o->lane)][o->cell] = field.specOf(*o).cellKind;
            }
            for (int lane = -1; lane <= 1; ++lane) {
                for (std::size_t m = 0; m < LaneOccupancy::kCells; ++m) {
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
        field.tick(0.0F, -1000.0F);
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
    field.fill(slots, runAt(8.0F), 0.0F, 0.22F); // the shipped density at the start line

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
        field.fill(slots, runAt(8.0F + (8.0F * progress)), progress, 0.22F + (0.28F * progress));
        if (field.liveCount() > liveBefore) {
            ++spawnedSteps;
        }
        field.tick(0.0F, playerZ);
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
            crowded.fill(many, runAt(8.0F), 1.0F, 1.0F); // never ticked: the pool fills up
        }
        CHECK(crowded.liveCount() == ObstacleField::kPoolSize);
        for (const PlacedChunk& s : many) {
            (void)crowded.occupancyOf(s);
        }
        crowded.tick(0.0F, -100000.0F);
        CHECK(crowded.liveCount() == 0);
    }
}

// ------------------------------------------------------------------ M4.5: origin rebase
namespace {

// How one live piece of the rebased field differs from its twin, or "" when it is the twin
// shifted by `shift` along z.
std::string pieceDifference(const Obstacle& p, const Obstacle& m, float shift) {
    if (m.lane != p.lane || m.cell != p.cell || m.spec != p.spec) {
        return "lane, cell or kind";
    }
    if (m.position.z != p.position.z + shift || m.position.x != p.position.x ||
        m.position.y != p.position.y) {
        return "position: " + std::to_string(m.position.z);
    }
    if (m.slotZEnd != p.slotZEnd + shift) {
        return "slotZEnd: " + std::to_string(m.slotZEnd);
    }
    const bool boxMoved = std::fabs(m.box.min.z - (p.box.min.z + shift)) <= 1e-3F &&
                          std::fabs(m.box.max.z - (p.box.max.z + shift)) <= 1e-3F;
    if (!boxMoved || m.box.min.x != p.box.min.x || m.box.max.y != p.box.max.y) {
        return "box: " + std::to_string(m.box.min.z);
    }
    return "";
}

// True when both grids hold the same kind in every cell.
bool sameGrid(const LaneOccupancy& a, const LaneOccupancy& b) {
    for (int lane = -1; lane <= 1; ++lane) {
        for (std::size_t metre = 0; metre < LaneOccupancy::kCells; ++metre) {
            if (a.at(lane, metre) != b.at(lane, metre)) {
                return false;
            }
        }
    }
    return true;
}

// A small box inside obstacle `o`, moved `dz` along z.
game::Aabb boxOn(const Obstacle& o, float dz) {
    const math::Vec3 c = o.position + math::Vec3(0.0F, 0.3F, dz);
    return game::Aabb{.min = c - math::Vec3(0.2F, 0.2F, 0.2F),
                      .max = c + math::Vec3(0.2F, 0.2F, 0.2F)};
}

// The first way `moved` is not `plain` shifted by `shift` along z, or "" when it is: every live
// piece, slot for slot what occupancyOf reports, and what a box on the nearest piece hits.
std::string shiftedDifference(const ObstacleField& plain, std::span<const PlacedChunk> plainSlots,
                              const ObstacleField& moved, std::span<const PlacedChunk> movedSlots,
                              float shift) {
    const std::vector<const Obstacle*> a = liveItems(plain);
    const std::vector<const Obstacle*> b = liveItems(moved);
    if (a.size() != b.size()) {
        return "live " + std::to_string(a.size()) + " against " + std::to_string(b.size());
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        const std::string difference = pieceDifference(*a[i], *b[i], shift);
        if (!difference.empty()) {
            return difference + ", piece " + std::to_string(i) + " at z " +
                   std::to_string(a[i]->position.z);
        }
    }
    for (std::size_t s = 0; s < plainSlots.size(); ++s) {
        if (!sameGrid(plain.occupancyOf(plainSlots[s]), moved.occupancyOf(movedSlots[s]))) {
            return "occupancy of slot " + std::to_string(s);
        }
    }
    if (a.empty()) {
        return "";
    }
    const Obstacle* p = plain.hit(boxOn(*a.front(), 0.0F));
    const Obstacle* m = moved.hit(boxOn(*a.front(), shift));
    if (p == nullptr || m == nullptr || p->lane != m->lane || p->cell != m->cell) {
        return "hit on the nearest piece";
    }
    if (shift != 0.0F && moved.hit(boxOn(*a.front(), 0.0F)) != nullptr) {
        return "a piece is still at its old z";
    }
    return "";
}

} // namespace

TEST_CASE("ObstacleField::rebaseOrigin: a rebased field is the unmoved one, shifted",
          "[game][obstacles][assets][rebase]") {
    constexpr float kShift = 40.0F * ChunkPrefab::kLength;
    const Assets assets;
    const ChunkPrefab straight = loadResolved(assets.kit, "straight");
    const ChunkPrefab corridor = loadResolved(assets.kit, "narrow_corridor");
    const ChunkPrefab stairs = loadResolved(assets.kit, "stairs");
    const std::array<const ChunkPrefab*, 3> prefabs{&straight, &corridor, &stairs};
    std::array<PlacedChunk, game::Track::kChunkCount> plainSlots{};
    for (std::size_t i = 0; i < plainSlots.size(); ++i) {
        plainSlots[i] = PlacedChunk{.zStart = -static_cast<float>(i + 1) * ChunkPrefab::kLength,
                                    .prefab = prefabs[i % 3]};
    }
    std::array<PlacedChunk, game::Track::kChunkCount> movedSlots = plainSlots;
    ObstacleField plain = assets.field(5);
    ObstacleField moved = assets.field(5);
    plain.fill(plainSlots, runAt(8.0F), 0.0F, 0.3F);
    moved.fill(movedSlots, runAt(8.0F), 0.0F, 0.3F);

    SECTION("one rebase moves positions, boxes, slot ends; a second fill adds nothing") {
        REQUIRE(plain.liveCount() > 0);
        const std::size_t before = g_allocations;
        moved.rebaseOrigin(kShift);
        CHECK(g_allocations == before);
        for (PlacedChunk& s : movedSlots) {
            s.zStart += kShift;
        }
        CHECK(shiftedDifference(plain, plainSlots, moved, movedSlots, kShift).empty());
        CHECK(moved.liveCount() == plain.liveCount());

        moved.fill(movedSlots, runAt(8.0F), 0.0F, 1.0F); // the frontier moved with the slots
        CHECK(moved.liveCount() == plain.liveCount());

        moved.rebaseOrigin(-kShift); // and back: the same field again
        for (PlacedChunk& s : movedSlots) {
            s.zStart -= kShift;
        }
        CHECK(shiftedDifference(plain, plainSlots, moved, movedSlots, 0.0F).empty());
    }
    SECTION("a 2.4 km walk with a rebase every 480 m lays, retires and hits the same") {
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

            const float progress = std::min(-playerZ / 600.0F, 1.0F);
            const float speed = 8.0F + (8.0F * progress);
            const float density = 0.22F + (0.28F * progress);
            const std::size_t liveBefore = plain.liveCount();
            plain.fill(plainSlots, runAt(speed), progress, density);
            moved.fill(movedSlots, runAt(speed), progress, density);
            spawned += plain.liveCount() - liveBefore;
            plain.tick(0.0F, playerZ);
            moved.tick(0.0F, playerZ + shift);

            if (-(playerZ + shift) >= kShift) { // what Game::rebaseIfFar asks
                moved.rebaseOrigin(kShift);
                for (PlacedChunk& s : movedSlots) {
                    s.zStart += kShift;
                }
                shift += kShift;
                ++rebases;
            }
            const std::string difference =
                shiftedDifference(plain, plainSlots, moved, movedSlots, shift);
            INFO("step " << step << ", shift " << shift << ": " << difference);
            REQUIRE(difference.empty());
        }
        CHECK(rebases == 5);
        CHECK(spawned > 100); // the comparison was not over two empty fields
    }
}
