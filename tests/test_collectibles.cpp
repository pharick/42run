// M4.23: the coins. One pickup, laid in lines of a coin a metre along a lane, with gaps between
// them. A line rises over a hop or a hurdle along the jump's own parabola, changes lane along the
// lane change's own curve, and stays clear of what a jump cannot pass. Then the score, the pops,
// the spin and hover, the origin rebase and the pool. Pure logic over the real kit and the
// `straight` chunk; the obstacles under the coins come from one-row patterns. No GL.

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/pattern.hpp"
#include "game/play/player.hpp"
#include "game/play/run_shape.hpp"
#include "game/world/aabb.hpp"
#include "game/world/chunk.hpp"
#include "game/world/kit.hpp"
#include "game/world/lane_occupancy.hpp"
#include "game/world/lanes.hpp"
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
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using assets::LoadedChunk;
using game::ChunkPrefab;
using game::Collected;
using game::Collectible;
using game::CollectibleField;
using game::Kit;
using game::LaneOccupancy;
using game::Obstacle;
using game::ObstacleField;
using game::PlacedChunk;
using game::RunShape;

namespace {

constexpr RunShape kRun{}; // the shipped game at its base speed: 8 m/s

RunShape runAt(float speed) {
    RunShape run;
    run.speed = speed;
    return run;
}

// The real kit and one real chunk, alive for the slots and the obstacle specs that point at them.
struct World {
    LoadedChunk straight = assets::loadedChunk(assets::chunkPath("straight"));

    // `count` slots of the straight chunk down the track, the first entered at z = 0.
    [[nodiscard]] std::vector<PlacedChunk> slots(std::size_t count) const {
        std::vector<PlacedChunk> out;
        out.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const float zEnd = -ChunkPrefab::kLength * static_cast<float>(i);
            out.push_back(
                {.zStart = zEnd - ChunkPrefab::kLength, .baseY = 0.0F, .prefab = &straight.prefab});
        }
        return out;
    }

    // Obstacles over `slots` from the one-row pattern `row` (`.` free, `j` hop, `J` hurdle, `D`
    // dodge), as dense as its gap allows; an empty `row` gives a field with nothing in it.
    [[nodiscard]] ObstacleField obstacles(std::string_view row, std::span<const PlacedChunk> slots,
                                          float speed = 8.0F) const {
        game::SpawnTuning spawn{};
        spawn.openingMeters = 0.0F;
        if (!row.empty()) {
            game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
            if (!game::parsePatternRow(row, single.rows[0])) {
                std::abort();
            }
            spawn.patterns.items[0] = single;
            spawn.patterns.count = 1;
        }
        const CaptureStderr capture;
        std::optional<ObstacleField> field =
            ObstacleField::create(straight.kit, spawn, game::PlayerTuning{}.maxJumpTop(), 3);
        if (!field) {
            std::abort();
        }
        field->reset(3);
        field->fill(slots, game::RunShape{.speed = speed}, 0.0F, 1.0F);
        return *field;
    }
};

CollectibleField makeField(const World& world, std::uint32_t seed) {
    const CaptureStderr capture;
    const std::optional<CollectibleField> field =
        CollectibleField::create(world.straight.kit, seed);
    if (!field) {
        std::abort();
    }
    return *field;
}

// The live coins, the nearest to the start line first.
std::vector<Collectible> coinsOf(const CollectibleField& field) {
    std::vector<Collectible> out;
    for (const Collectible& c : field.items()) {
        if (c.live) {
            out.push_back(c);
        }
    }
    std::ranges::sort(out, std::ranges::greater{},
                      [](const Collectible& c) { return c.position.z; });
    return out;
}

// The lane a coin is in, or nullopt for a coin between two lanes.
std::optional<int> laneOf(const Collectible& coin) {
    for (int lane = game::kMinLane; lane <= game::kMaxLane; ++lane) {
        if (std::fabs(coin.position.x - game::laneX(lane)) < 0.02F) {
            return lane;
        }
    }
    return std::nullopt;
}

// The cell of a coin, counted from the start line: metre 0 is z in (-1, 0].
std::size_t cellOf(const Collectible& coin) {
    return static_cast<std::size_t>(-coin.position.z);
}

// The coins cut into lines: a new one wherever two neighbours are more than a metre apart.
std::vector<std::vector<Collectible>> linesOf(const std::vector<Collectible>& coins) {
    std::vector<std::vector<Collectible>> out;
    for (const Collectible& coin : coins) {
        if (out.empty() || out.back().back().position.z - coin.position.z > 1.5F) {
            out.emplace_back();
        }
        out.back().push_back(coin);
    }
    return out;
}

// What a field holds, as plain numbers: to compare two fields coin for coin.
std::set<std::tuple<long, long, long>> placesOf(const CollectibleField& field, float shift = 0.0F) {
    std::set<std::tuple<long, long, long>> out;
    for (const Collectible& c : coinsOf(field)) {
        out.emplace(std::lround(c.position.x * 1000.0F), std::lround(c.position.y * 1000.0F),
                    std::lround((c.position.z - shift) * 1000.0F));
    }
    return out;
}

// The kind of the cell (`lane`, `cell` from the start line) over a chain of slots.
game::CellKind kindAt(const ObstacleField& obstacles, std::span<const PlacedChunk> slots, int lane,
                      std::size_t cell) {
    const std::size_t slot = cell / LaneOccupancy::kCells;
    if (slot >= slots.size()) {
        return game::CellKind::Dodge;
    }
    return obstacles.occupancyOf(slots[slot]).at(lane, cell % LaneOccupancy::kCells);
}

// How high over a coin on the ground the coin `coin` of `lane` should sit: the highest of the
// arcs over the jumpable obstacles of its lane. Sets `over` when it is right over one of them.
float expectedLift(const ObstacleField& obstacles, const Collectible& coin, int lane,
                   const RunShape& run, bool& over) {
    float lift = 0.0F;
    over = false;
    for (const Obstacle& o : obstacles.items()) {
        if (o.live && o.lane == lane && game::isJumpable(obstacles.specOf(o).cellKind)) {
            const float along = coin.position.z - o.position.z;
            lift = std::max(lift, CollectibleField::liftAt(along, run));
            over = over || std::fabs(along) < 0.25F;
        }
    }
    return lift;
}

// Checks every coin of `field` against the arcs it should follow. Adds the top coins it met
// to `apexes` and the lifted ones to `lifted`.
void checkArcs(const CollectibleField& field, const ObstacleField& obstacles, const RunShape& run,
               int& apexes, int& lifted) {
    for (const Collectible& coin : coinsOf(field)) {
        INFO("coin at z " << coin.position.z << " x " << coin.position.x);
        const std::optional<int> lane = laneOf(coin);
        if (!lane) {
            // Between two lanes: on the ground, and never an arc's top.
            CHECK(coin.position.y == Catch::Approx(CollectibleField::kHeight).margin(1e-3));
            CHECK_FALSE(coin.apex);
            continue;
        }
        bool over = false;
        const float lift = expectedLift(obstacles, coin, lane.value_or(0), run, over);
        CHECK(coin.position.y == Catch::Approx(CollectibleField::kHeight + lift).margin(1e-3));
        CHECK(coin.apex == over);
        // The top of the arc is the jump's own height above a coin on the ground.
        CHECK((!over || lift == Catch::Approx(run.jumpHeight).margin(1e-3)));
        apexes += over ? 1 : 0;
        lifted += lift > 0.0F ? 1 : 0;
    }
}

// Checks that every coin of `field` is clear of the obstacles: outside every box, and either in
// a lane with no Dodge for the lead-out, or between two lanes that are both free. Returns the
// number of coins.
std::size_t checkClear(const CollectibleField& field, const ObstacleField& obstacles,
                       std::span<const PlacedChunk> slots) {
    const std::vector<Collectible> coins = coinsOf(field);
    for (const Collectible& coin : coins) {
        INFO("coin at z " << coin.position.z << " x " << coin.position.x << " y "
                          << coin.position.y);
        CHECK(std::ranges::none_of(obstacles.items(), [&](const Obstacle& o) {
            return o.live && o.box.overlapsSphere(coin.position, field.radius());
        }));
        const std::size_t cell = cellOf(coin);
        if (const std::optional<int> lane = laneOf(coin)) {
            for (std::size_t i = 0; i <= static_cast<std::size_t>(CollectibleField::kLeadOut);
                 ++i) {
                CHECK(kindAt(obstacles, slots, *lane, cell + i) != game::CellKind::Dodge);
            }
        } else {
            const int low = coin.position.x < 0.0F ? -1 : 0;
            CHECK(kindAt(obstacles, slots, low, cell) == game::CellKind::Free);
            CHECK(kindAt(obstacles, slots, low + 1, cell) == game::CellKind::Free);
        }
    }
    return coins.size();
}

// A player box that swallows the point `at`: half a metre each way.
game::Aabb boxAround(math::Vec3 at) {
    return {.min = at - math::Vec3(0.5F, 0.5F, 0.5F), .max = at + math::Vec3(0.5F, 0.5F, 0.5F)};
}

/** Where `model` puts the mesh's origin, world. */
math::Vec3 centreOf(const math::Mat4& model) {
    return math::transformPoint(model, math::Vec3(0.0F, 0.0F, 0.0F));
}

/** True when the two matrices agree in every element to 1e-5. */
bool sameMatrix(const math::Mat4& a, const math::Mat4& b) {
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            if (std::fabs(a.at(row, col) - b.at(row, col)) > 1e-5F) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

// ------------------------------------------------------------------ the two curves
TEST_CASE("liftAt is the jump's own parabola over the obstacle", "[game][collectibles]") {
    const float length = kRun.speed * kRun.jumpDuration; // 4.8 m at 8 m/s

    SECTION("the jump's height over the obstacle, the floor at takeoff and landing, 0 beyond") {
        CHECK(CollectibleField::liftAt(0.0F, kRun) == Catch::Approx(kRun.jumpHeight));
        CHECK(CollectibleField::liftAt(0.5F * length, kRun) == 0.0F);
        CHECK(CollectibleField::liftAt(-0.5F * length, kRun) == 0.0F);
        CHECK(CollectibleField::liftAt(10.0F, kRun) == 0.0F);
        CHECK(CollectibleField::liftAt(-10.0F, kRun) == 0.0F);
        CHECK(CollectibleField::liftAt(1.0F, kRun) ==
              Catch::Approx(CollectibleField::liftAt(-1.0F, kRun)));
        CHECK(CollectibleField::liftAt(1.0F, kRun) < kRun.jumpHeight);
        CHECK(CollectibleField::liftAt(1.0F, kRun) > 0.0F);
    }
    SECTION("twice the speed is twice the length: the same height, reached twice as far out") {
        const RunShape fast = runAt(16.0F);
        CHECK(CollectibleField::liftAt(0.0F, fast) == Catch::Approx(kRun.jumpHeight));
        CHECK(CollectibleField::liftAt(3.0F, kRun) == 0.0F); // past the end at 8 m/s
        CHECK(CollectibleField::liftAt(3.0F, fast) > 0.5F);  // still high at 16 m/s
        CHECK(CollectibleField::liftAt(2.0F, fast) ==
              Catch::Approx(CollectibleField::liftAt(1.0F, kRun)));
    }
    SECTION("it is the path a real Player flies: its feet at each step of a jump") {
        for (const float speed : {8.0F, 16.0F}) {
            const RunShape run = runAt(speed);
            game::Player player;
            constexpr float kDt = 1.0F / 120.0F;
            player.update(kDt, game::PlayInput{.jump = true});
            player.moveForward(speed * kDt);
            float worst = 0.0F;
            int steps = 1;
            while (player.state() == game::PlayerState::Airborne && steps < 200) {
                // The jump took off at z = 0 and comes down a jump's length further on.
                const float fromMiddle = -player.z() - (0.5F * speed * run.jumpDuration);
                worst = std::max(worst,
                                 std::fabs(player.y() - CollectibleField::liftAt(fromMiddle, run)));
                player.update(kDt, game::PlayInput{});
                player.moveForward(speed * kDt);
                ++steps;
            }
            INFO("speed " << speed << ", " << steps << " steps");
            CHECK(steps > 60); // 0.6 s at 120 Hz
            // The player's jump is stepped at 120 Hz, the arc is the smooth curve: a few
            // centimetres apart at the most, a tenth of a coin's reach.
            CHECK(worst < 0.1F);
        }
    }
    SECTION("a run that stands still has no arc") {
        CHECK(CollectibleField::liftAt(0.0F, runAt(0.0F)) == 0.0F);
    }
}

TEST_CASE("shiftRemaining is the lane change's own curve", "[game][collectibles]") {
    SECTION("all of the way left at the start, almost none after shiftCells metres") {
        CHECK(CollectibleField::shiftRemaining(0.0F, kRun) == 1.0F);
        CHECK(CollectibleField::shiftRemaining(-1.0F, kRun) == 1.0F);
        CHECK(CollectibleField::shiftRemaining(1.0F, kRun) < 1.0F);
        CHECK(CollectibleField::shiftRemaining(2.0F, kRun) <
              CollectibleField::shiftRemaining(1.0F, kRun));
        const auto cells = static_cast<float>(CollectibleField::shiftCells(kRun));
        CHECK(CollectibleField::shiftRemaining(cells, kRun) < 0.06F); // within 6% of the new lane
    }
    SECTION("a shift takes 3 cells at 8 m/s and 5 at 16 m/s, never none and never too many") {
        CHECK(CollectibleField::shiftCells(runAt(8.0F)) == 3);
        CHECK(CollectibleField::shiftCells(runAt(16.0F)) == 5);
        CHECK(CollectibleField::shiftCells(runAt(0.1F)) == 1);
        CHECK(CollectibleField::shiftCells(runAt(500.0F)) == CollectibleField::kMaxShift);
    }
    SECTION("it is the path a real Player takes: its x at each step after the key") {
        for (const float speed : {8.0F, 16.0F}) {
            const RunShape run = runAt(speed);
            game::Player player;
            constexpr float kDt = 1.0F / 120.0F;
            player.update(kDt, game::PlayInput{.right = true});
            player.moveForward(speed * kDt);
            float worst = 0.0F;
            for (int step = 1; step < 120; ++step) {
                const float left = (game::laneX(1) - player.x()) / game::kLaneWidth;
                worst = std::max(
                    worst, std::fabs(left - CollectibleField::shiftRemaining(-player.z(), run)));
                player.update(kDt, game::PlayInput{});
                player.moveForward(speed * kDt);
            }
            INFO("speed " << speed);
            CHECK(worst < 0.01F); // of a lane's width: 2 cm
        }
    }
}

// ------------------------------------------------------------------ create, reset
TEST_CASE("CollectibleField::create resolves the coin from the kit",
          "[game][collectibles][assets]") {
    const World world;

    SECTION("the real kit: mesh() is the kit position of the coin, the one pickup") {
        const CollectibleField field = makeField(world, 1);
        const game::KitAsset* coin = world.straight.kit.find(game::kCoinAsset);
        REQUIRE(coin != nullptr);
        CHECK(field.mesh() == coin->index);
        CHECK(game::kCoinAsset == "coin");
    }
    SECTION("the pickup radius is the coin's sphere in the kit, not a number of the field's") {
        const CollectibleField field = makeField(world, 1);
        const game::KitAsset* coin = world.straight.kit.find(game::kCoinAsset);
        REQUIRE(coin != nullptr);
        REQUIRE(coin->collider == game::ColliderKind::Sphere);
        CHECK(field.radius() == coin->radius);

        // `if`, not REQUIRE alone: clang-tidy does not take REQUIRE for a guard of an optional.
        const std::optional<Kit> wide =
            Kit::parse("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0.75\n", "kit.txt");
        REQUIRE(wide.has_value());
        if (wide) {
            const std::optional<CollectibleField> other = CollectibleField::create(*wide, 1);
            REQUIRE(other.has_value());
            if (other) {
                CHECK(other->radius() == 0.75F);
            }
        }
    }
    SECTION("a coin without a sphere collider: nullopt and the reason names it") {
        for (const std::string_view collider : {"none", "box"}) {
            const std::optional<Kit> kit = Kit::parse("asset coin models/coin.obj 52 0 0 0 1 1 1 " +
                                                          std::string(collider) + "\n",
                                                      "kit.txt");
            REQUIRE(kit.has_value());
            if (kit) {
                const CaptureStderr err;
                CHECK_FALSE(CollectibleField::create(*kit, 1).has_value());
                CHECK(err.str() == "game: kit asset 'coin' has no sphere collider\n");
            }
        }
    }
    SECTION("a kit without the coin: nullopt and the reason names it") {
        const Kit empty;
        const CaptureStderr err;
        CHECK_FALSE(CollectibleField::create(empty, 1).has_value());
        CHECK(err.str().find("'coin'") != std::string::npos);
    }
    SECTION("a fresh field, and a reset one, is empty with score 0") {
        CollectibleField field = makeField(world, 1);
        CHECK(field.liveCount() == 0);
        CHECK(field.score() == 0);
        const std::vector<PlacedChunk> slots = world.slots(6);
        field.fill(slots, world.obstacles("", slots), kRun);
        REQUIRE(field.liveCount() > 0);
        field.reset(1);
        CHECK(field.liveCount() == 0);
        CHECK(field.popCount() == 0);
        CHECK(field.score() == 0);
    }
}

// ------------------------------------------------------------------ lines
TEST_CASE("CollectibleField::fill lays lines: a coin a metre along a lane, then a gap",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(40);
    const ObstacleField nothing = world.obstacles("", slots);
    CollectibleField field = makeField(world, 7);
    // Enough room for a long strip: the test retires nothing, so it lays slot by slot and reads
    // each slot's coins before the pool would fill.
    std::vector<Collectible> coins;
    for (std::size_t count = 2; count <= slots.size(); ++count) {
        field.fill({slots.data(), count}, nothing, kRun);
        for (const Collectible& coin : coinsOf(field)) {
            coins.push_back(coin);
        }
        field.tick(0.0F, -1.0e6F); // the player far down the track: everything laid is retired
    }
    std::ranges::sort(coins, std::ranges::greater{},
                      [](const Collectible& c) { return c.position.z; });
    REQUIRE(coins.size() > 150);

    SECTION("every coin is on a cell's center, a metre above the floor, in or between the lanes") {
        for (const Collectible& coin : coins) {
            const float z = coin.position.z;
            CHECK(z - std::floor(z) == Catch::Approx(0.5F).margin(1e-3));
            CHECK(coin.position.y == Catch::Approx(CollectibleField::kHeight).margin(1e-3));
            CHECK(coin.position.x >= game::laneX(game::kMinLane) - 1e-3F);
            CHECK(coin.position.x <= game::laneX(game::kMaxLane) + 1e-3F);
            CHECK_FALSE(coin.apex); // nothing to jump over on an empty track
        }
    }
    SECTION("one coin a cell: no two share a metre") {
        for (std::size_t i = 1; i < coins.size(); ++i) {
            CHECK(coins[i - 1].position.z - coins[i].position.z >= 1.0F - 1e-3F);
        }
    }
    SECTION("a line is kLineMin to kLineMax coins, a gap kGapMin to kGapMax cells") {
        const std::vector<std::vector<Collectible>> lines = linesOf(coins);
        REQUIRE(lines.size() > 8);
        // The last line may still be running at the end of the strip.
        for (std::size_t i = 0; i + 1 < lines.size(); ++i) {
            INFO("line " << i);
            CHECK(std::cmp_greater_equal(lines[i].size(), CollectibleField::kLineMin));
            CHECK(std::cmp_less_equal(lines[i].size(), CollectibleField::kLineMax));
            const float gap = lines[i].back().position.z - lines[i + 1].front().position.z - 1.0F;
            CHECK(gap >= static_cast<float>(CollectibleField::kGapMin) - 1e-3F);
            CHECK(gap <= static_cast<float>(CollectibleField::kGapMax) + 1e-3F);
        }
        // Long lines, not bunches of three.
        CHECK(std::ranges::any_of(lines, [](const auto& line) { return line.size() >= 16; }));
    }
    SECTION("a line runs through the edge between two slots") {
        const std::vector<std::vector<Collectible>> lines = linesOf(coins);
        CHECK(std::ranges::any_of(lines, [](const auto& line) {
            return cellOf(line.front()) / LaneOccupancy::kCells !=
                   cellOf(line.back()) / LaneOccupancy::kCells;
        }));
    }
    SECTION("the run opens with a short gap, not with a coin on the start line") {
        CHECK(std::cmp_greater_equal(cellOf(coins.front()), CollectibleField::kGapMin));
    }
    SECTION("the lines use all three lanes") {
        std::set<int> lanes;
        for (const Collectible& coin : coins) {
            if (const std::optional<int> lane = laneOf(coin)) {
                lanes.insert(*lane);
            }
        }
        CHECK(lanes.size() == 3);
    }
    SECTION("neighbours in a line ripple: their phases step by kPhaseStep") {
        const std::vector<Collectible> line = linesOf(coins).front();
        REQUIRE(line.size() >= 3);
        CHECK(line[0].phase == 0.0F);
        CHECK(line[1].phase == Catch::Approx(CollectibleField::kPhaseStep));
        CHECK(line[2].phase == Catch::Approx(2.0F * CollectibleField::kPhaseStep));
    }
}

TEST_CASE("CollectibleField::fill goes slot by slot, and the farthest slot waits",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(8);
    const ObstacleField nothing = world.obstacles("", slots);
    CollectibleField field = makeField(world, 7);
    field.fill(slots, nothing, kRun);
    const auto laid = placesOf(field);
    REQUIRE_FALSE(laid.empty());

    SECTION("the last slot has no coin yet: its arcs and its look-ahead need the slot after it") {
        for (const Collectible& coin : coinsOf(field)) {
            CHECK(coin.position.z > slots.back().zEnd());
        }
    }
    SECTION("calling again with the same slots adds nothing") {
        field.fill(slots, nothing, kRun);
        CHECK(placesOf(field) == laid);
    }
    SECTION("one slot more fills the one that waited, and nothing behind it changes") {
        const std::vector<PlacedChunk> more = world.slots(9);
        field.fill(more, world.obstacles("", more), kRun);
        const auto now = placesOf(field);
        CHECK(std::ranges::includes(now, laid));
        CHECK(now.size() > laid.size());
    }
    SECTION("the order of the slots in the ring does not matter") {
        // Back to front and turned by two: no slot keeps its place or its neighbour's order.
        std::vector<PlacedChunk> shuffled = slots;
        std::ranges::reverse(shuffled);
        std::ranges::rotate(shuffled, shuffled.begin() + 2);
        CollectibleField other = makeField(world, 7);
        other.fill(shuffled, nothing, kRun);
        CHECK(placesOf(other) == laid);
    }
    SECTION("a slot without a prefab stops the fill there") {
        std::vector<PlacedChunk> broken = slots;
        broken[3].prefab = nullptr;
        CollectibleField other = makeField(world, 7);
        other.fill(broken, nothing, kRun);
        for (const Collectible& coin : coinsOf(other)) {
            CHECK(coin.position.z > broken[2].zEnd()); // slot 2 waits for slot 3
        }
    }
    SECTION("a seed lays the same lines again, another seed other ones") {
        CollectibleField again = makeField(world, 7);
        again.fill(slots, nothing, kRun);
        CHECK(placesOf(again) == laid);
        CollectibleField other = makeField(world, 8);
        other.fill(slots, nothing, kRun);
        CHECK(placesOf(other) != laid);
    }
    SECTION("reset forgets the frontier and the line it was in") {
        field.reset(7);
        field.fill(slots, nothing, kRun);
        CHECK(placesOf(field) == laid);
    }
}

// ------------------------------------------------------------------ diagonals
TEST_CASE("A line changes lane along the lane change's curve", "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(60);
    const ObstacleField nothing = world.obstacles("", slots);

    for (const float speed : {8.0F, 16.0F}) {
        const RunShape run = runAt(speed);
        CollectibleField field = makeField(world, 11);
        std::vector<Collectible> coins;
        for (std::size_t count = 2; count <= slots.size(); ++count) {
            field.fill({slots.data(), count}, nothing, run);
            for (const Collectible& coin : coinsOf(field)) {
                coins.push_back(coin);
            }
            field.tick(0.0F, -1.0e6F);
        }
        std::ranges::sort(coins, std::ranges::greater{},
                          [](const Collectible& c) { return c.position.z; });
        const int cells = CollectibleField::shiftCells(run);

        int shifts = 0;
        for (std::size_t i = 0; i + static_cast<std::size_t>(cells) + 3 < coins.size(); ++i) {
            // A shift begins at a coin in a lane whose next coin is between two lanes.
            const std::optional<int> from = laneOf(coins[i]);
            if (!from || laneOf(coins[i + 1])) {
                continue;
            }
            ++shifts;
            INFO("speed " << speed << ", shift at z " << coins[i].position.z);
            const std::size_t last = i + static_cast<std::size_t>(cells);
            // It lands in the lane next door: the line goes on there, a metre after the shift's
            // last coin, for kAfterShift coins at the least.
            const std::optional<int> to = laneOf(coins[last + 1]);
            REQUIRE(to.has_value());
            CHECK(std::abs(to.value_or(0) - from.value_or(0)) == 1);
            for (std::size_t after = 1;
                 after <= static_cast<std::size_t>(CollectibleField::kAfterShift); ++after) {
                CHECK(coins[last].position.z - coins[last + after].position.z ==
                      Catch::Approx(static_cast<float>(after)).margin(1e-3));
                CHECK(laneOf(coins[last + after]) == to);
            }
            const float xFrom = game::laneX(from.value_or(0));
            const float xTo = game::laneX(to.value_or(0));
            for (int step = 1; step <= cells; ++step) {
                const Collectible& coin = coins[i + static_cast<std::size_t>(step)];
                // A metre a coin, no gap in the shift.
                CHECK(coins[i].position.z - coin.position.z ==
                      Catch::Approx(static_cast<float>(step)).margin(1e-3));
                const float left = CollectibleField::shiftRemaining(static_cast<float>(step), run);
                CHECK(coin.position.x == Catch::Approx(xTo + ((xFrom - xTo) * left)).margin(1e-4));
                CHECK(coin.position.y == Catch::Approx(CollectibleField::kHeight).margin(1e-3));
                CHECK_FALSE(coin.apex);
            }
            // The curve is the player's: a player who presses the key at the shift's first coin
            // is never further from a coin than half its box and the coin's radius.
            game::Player player;
            constexpr float kDt = 1.0F / 120.0F;
            const game::PlayInput key{.left = xTo<xFrom, .right = xTo> xFrom};
            player.update(kDt, key);
            player.moveForward(speed * kDt);
            int next = 1;
            while (next <= cells) {
                if (-player.z() >= static_cast<float>(next)) {
                    const Collectible& coin = coins[i + static_cast<std::size_t>(next)];
                    const float playerX = xFrom + player.x(); // the player started in lane 0
                    CHECK(std::fabs(playerX - coin.position.x) <
                          (0.5F * game::Player::kSize.x) + field.radius() - 0.1F);
                    ++next;
                }
                player.update(kDt, game::PlayInput{});
                player.moveForward(speed * kDt);
            }
        }
        INFO("speed " << speed);
        CHECK(shifts >= 5);
    }
}

// ------------------------------------------------------------------ arcs
TEST_CASE("A line rises over a hop and a hurdle along the jump", "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(9);

    for (const std::string_view row : {".J.", "j.j", "J.j", "jJj"}) {
        for (const float speed : {8.0F, 16.0F}) {
            const RunShape run = runAt(speed);
            const ObstacleField obstacles = world.obstacles(row, slots, speed);
            REQUIRE(
                std::ranges::any_of(obstacles.items(), [](const Obstacle& o) { return o.live; }));
            int apexes = 0;
            int lifted = 0;
            for (std::uint32_t seed = 1; seed <= 6; ++seed) {
                INFO("row " << row << ", speed " << speed << ", seed " << seed);
                CollectibleField field = makeField(world, seed);
                field.fill(slots, obstacles, run);
                checkArcs(field, obstacles, run, apexes, lifted);
            }
            INFO("row " << row << ", speed " << speed);
            CHECK(apexes >= 2);
            CHECK(lifted > apexes); // an arc is more than its top coin
        }
    }
}

TEST_CASE("No coin is in an obstacle, on a Dodge, or close before one in its lane",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(9);

    for (const std::string_view row : {".D.", "D.D", "D..", "DJ.", "jD.", ".J.", "jJj", "D.J"}) {
        for (const float speed : {8.0F, 16.0F}) {
            const ObstacleField obstacles = world.obstacles(row, slots, speed);
            std::size_t total = 0;
            for (std::uint32_t seed = 1; seed <= 8; ++seed) {
                INFO("row " << row << ", speed " << speed << ", seed " << seed);
                CollectibleField field = makeField(world, seed);
                field.fill(slots, obstacles, runAt(speed));
                total += checkClear(field, obstacles, slots);
            }
            INFO("row " << row << ", speed " << speed);
            CHECK(total > 40); // the obstacles do not starve the track of coins
        }
    }
}

// ------------------------------------------------------------------ collect
TEST_CASE("CollectibleField::collect takes a coin once: one point, and whether it was an arc's top",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(9);
    const ObstacleField obstacles = world.obstacles(".J.", slots);
    // The first seed whose lines cross a hurdle in these nine slots.
    CollectibleField field = makeField(world, 1);
    for (std::uint32_t seed = 1; seed < 50; ++seed) {
        field.reset(seed);
        field.fill(slots, obstacles, kRun);
        if (std::ranges::any_of(field.items(),
                                [](const Collectible& c) { return c.live && c.apex; })) {
            break;
        }
    }
    const std::vector<Collectible> coins = coinsOf(field);
    REQUIRE(coins.size() > 10);
    const auto top = std::ranges::find_if(coins, [](const Collectible& c) { return c.apex; });
    const auto ground = std::ranges::find_if(coins, [](const Collectible& c) {
        return c.position.y < CollectibleField::kHeight + 0.01F;
    });
    REQUIRE(top != coins.end());
    REQUIRE(ground != coins.end());

    SECTION("a box around a coin takes it; the same box again takes nothing") {
        const std::size_t before = field.liveCount();
        const Collected taken = field.collect(boxAround(ground->position));
        CHECK(taken.coins == 1);
        CHECK_FALSE(taken.apex);
        CHECK(field.score() == 1);
        CHECK(field.liveCount() == before - 1);
        const Collected again = field.collect(boxAround(ground->position));
        CHECK(again.coins == 0);
        CHECK(field.score() == 1);
    }
    SECTION("the top coin of an arc says so") {
        const Collected taken = field.collect(boxAround(top->position));
        CHECK(taken.coins >= 1);
        CHECK(taken.apex);
    }
    SECTION("the sphere is the kit's, 0.3 m: a box 0.29 m away collects, 0.31 m away does not") {
        REQUIRE(field.radius() == 0.3F);
        const math::Vec3 at = ground->position;
        const auto beside = [&](float gap) {
            return game::Aabb{.min = at + math::Vec3(gap, -0.1F, -0.1F),
                              .max = at + math::Vec3(gap + 0.2F, 0.1F, 0.1F)};
        };
        CHECK(field.collect(beside(0.31F)).coins == 0);
        CHECK(field.collect(beside(0.29F)).coins == 1);
    }
    SECTION("a box over the whole track takes every coin, each for one point") {
        const game::Aabb all{.min = math::Vec3(-10.0F, -10.0F, -1000.0F),
                             .max = math::Vec3(10.0F, 10.0F, 10.0F)};
        const Collected taken = field.collect(all);
        CHECK(std::cmp_equal(taken.coins, coins.size()));
        CHECK(taken.apex);
        CHECK(std::cmp_equal(field.score(), coins.size()));
        CHECK(field.liveCount() == 0);
    }
}

// ------------------------------------------------------------------ the pop
TEST_CASE("CollectibleField: a taken coin starts a pop that travels with the player",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(6);
    CollectibleField field = makeField(world, 7);
    field.fill(slots, world.obstacles("", slots), kRun);
    field.tick(0.3F, 0.0F); // a clock that is not 0: the coin hovers and has turned
    const std::vector<Collectible> coins = coinsOf(field);
    REQUIRE_FALSE(coins.empty());
    const Collectible first = coins.front();
    const math::Mat4 drawn = field.transformOf(first);
    // The player is 0.3 m short of the coin when its box reaches it.
    const float playerZ = first.position.z + 0.3F;
    REQUIRE(
        field.collect(boxAround(math::Vec3(first.position.x, first.position.y, playerZ))).coins ==
        1);
    REQUIRE(field.pops().size() == 1);

    SECTION("it starts exactly as the coin was drawn, hover and spin included") {
        const CollectibleField::Pop& pop = field.pops().front();
        CHECK(pop.mesh == field.mesh());
        CHECK(pop.age == 0.0F);
        CHECK(pop.position.z == Catch::Approx(-0.3F).margin(1e-4));
        CHECK(sameMatrix(CollectibleField::transformOf(pop, playerZ), drawn));
    }
    SECTION("it keeps its distance from the player, wherever the player is drawn") {
        field.tick(0.1F, 0.0F);
        const CollectibleField::Pop& pop = field.pops().front();
        const math::Vec3 here = centreOf(CollectibleField::transformOf(pop, playerZ));
        const math::Vec3 there = centreOf(CollectibleField::transformOf(pop, playerZ - 5.0F));
        CHECK(here.z == Catch::Approx(first.position.z).margin(1e-4));
        CHECK(there.z == Catch::Approx(first.position.z - 5.0F).margin(1e-4));
        CHECK(here.x == first.position.x);
        CHECK(there.x == here.x);
        CHECK(there.y == here.y);
    }
    SECTION("an origin rebase leaves it alone: its z is a distance, not a place") {
        const math::Vec3 before = field.pops().front().position;
        field.rebaseOrigin(240.0F);
        CHECK(field.pops().front().position == before);
    }
}

TEST_CASE("CollectibleField::transformOf a pop: it climbs as it shrinks, spins, and never to 0",
          "[game][collectibles]") {
    const float duration = CollectibleField::kPopDuration;
    const float playerZ = -40.0F;
    const math::Vec3 taken(2.0F, 1.0F, -0.5F); // x and y world, z from the player
    const auto at = [&](float age) {
        return CollectibleField::transformOf(
            CollectibleField::Pop{.position = taken, .mesh = {}, .angle = 0.5F, .age = age},
            playerZ);
    };
    // A turn about y leaves the y axis alone, so the size is the middle of the matrix.
    const auto sizeAt = [&](float age) { return at(age).at(1, 1); };
    const auto riseAt = [&](float age) { return centreOf(at(age)).y - taken.y; };

    SECTION("it stays in its lane and ahead of the player by what it was") {
        for (const float age : {0.0F, 0.4F * duration, duration}) {
            CHECK(centreOf(at(age)).x == taken.x);
            CHECK(centreOf(at(age)).z == Catch::Approx(playerZ + taken.z));
        }
    }
    SECTION("it climbs kPopRise at an even pace, and well over the runner's head") {
        STATIC_CHECK(CollectibleField::kHeight + CollectibleField::kPopRise > 1.7F + 0.5F);
        CHECK(riseAt(0.0F) == 0.0F);
        CHECK(riseAt(0.5F * duration) ==
              Catch::Approx(0.5F * CollectibleField::kPopRise).margin(1e-5));
        CHECK(riseAt(duration) == Catch::Approx(CollectibleField::kPopRise).margin(1e-5));
    }
    SECTION("it is full size at the start and kPopEndScale at the end, shrinking as it climbs") {
        const float gone = 1.0F - CollectibleField::kPopEndScale;
        CHECK(sizeAt(0.0F) == Catch::Approx(1.0F));
        CHECK(sizeAt(0.5F * duration) == Catch::Approx(1.0F - (0.5F * gone)).margin(1e-5));
        // Every step up is a step smaller: the two go together.
        float before = sizeAt(0.0F);
        for (const float part : {0.2F, 0.4F, 0.6F, 0.8F, 1.0F}) {
            CHECK(sizeAt(part * duration) < before);
            CHECK(riseAt(part * duration) > riseAt((part - 0.2F) * duration));
            before = sizeAt(part * duration);
        }
        CHECK(sizeAt(duration) == Catch::Approx(CollectibleField::kPopEndScale).margin(1e-5));
    }
    SECTION("the size never reaches 0, so the normal matrix exists, even past the end") {
        STATIC_CHECK(CollectibleField::kPopEndScale > 0.0F);
        CHECK(sizeAt(3.0F * duration) ==
              Catch::Approx(CollectibleField::kPopEndScale).margin(1e-5));
        CHECK(riseAt(3.0F * duration) == Catch::Approx(CollectibleField::kPopRise).margin(1e-5));
    }
    SECTION("it spins about y from the angle it had, at kPopSpinRate") {
        const float age = 0.4F * duration;
        const float angle = 0.5F + (age * CollectibleField::kPopSpinRate);
        CHECK(at(age).at(0, 0) == Catch::Approx(sizeAt(age) * std::cos(angle)).margin(1e-4));
        CHECK(at(0.0F).at(0, 0) == Catch::Approx(std::cos(0.5F)).margin(1e-5));
    }
}

// ------------------------------------------------------------------ tick, pops, transform
TEST_CASE("CollectibleField::tick retires coins behind the player and ages the pops",
          "[game][collectibles][assets]") {
    const World world;
    const std::vector<PlacedChunk> slots = world.slots(6);
    CollectibleField field = makeField(world, 7);
    field.fill(slots, world.obstacles("", slots), kRun);
    const std::vector<Collectible> coins = coinsOf(field);
    REQUIRE_FALSE(coins.empty());
    const Collectible first = coins.front();

    SECTION("a coin stays while the player is ahead of it or within the recycle margin") {
        field.tick(0.0F, first.position.z - game::Track::kRecycleMargin + 0.1F);
        CHECK(field.liveCount() == coins.size());
    }
    SECTION("once the player is kRecycleMargin past it, it is retired, with no point") {
        field.tick(0.0F, first.position.z - game::Track::kRecycleMargin - 0.1F);
        CHECK(field.liveCount() == coins.size() - 1);
        CHECK(field.score() == 0);
    }
    SECTION("a pop lives kPopDuration and then frees its place") {
        REQUIRE(field.collect(boxAround(first.position)).coins == 1);
        field.tick(CollectibleField::kPopDuration - 0.01F, 0.0F);
        CHECK(field.popCount() == 1);
        field.tick(0.02F, 0.0F);
        CHECK(field.popCount() == 0);
    }
    SECTION("more than kMaxPops pickups at once keeps kMaxPops of them") {
        const game::Aabb all{.min = math::Vec3(-10.0F, -10.0F, -1000.0F),
                             .max = math::Vec3(10.0F, 10.0F, 10.0F)};
        REQUIRE(std::cmp_greater(field.collect(all).coins, CollectibleField::kMaxPops));
        CHECK(field.popCount() == CollectibleField::kMaxPops);
    }
    SECTION("a live coin spins about y and hovers around its rest position") {
        const Collectible& item = *std::ranges::find_if(
            field.items(), [](const Collectible& c) { return c.live && c.phase == 0.0F; });
        const math::Mat4 rest = field.transformOf(item);
        CHECK(math::transformPoint(rest, math::Vec3(0.0F, 0.0F, 0.0F)) == item.position);
        field.tick(0.25F, 0.0F);
        const math::Mat4 later = field.transformOf(item);
        const math::Vec3 at = math::transformPoint(later, math::Vec3(0.0F, 0.0F, 0.0F));
        CHECK(at.x == item.position.x);
        CHECK(at.z == item.position.z);
        CHECK(std::fabs(at.y - item.position.y) <= CollectibleField::kHoverAmplitude + 1e-5F);
        // A quarter second of spin about y: the x axis has turned by kSpinRate / 4 radians.
        CHECK(later.at(0, 0) ==
              Catch::Approx(std::cos(0.25F * CollectibleField::kSpinRate)).margin(1e-4));
        CHECK(later.at(1, 1) == Catch::Approx(1.0F));
    }
}

// ------------------------------------------------------------------ a long run
TEST_CASE("CollectibleField: a long run keeps laying, never overflows, and a rebase moves nothing",
          "[game][collectibles][assets]") {
    const World world;
    constexpr std::size_t kWindow = 9;  // the track's ring
    constexpr std::size_t kSlots = 200; // 2.4 km

    // The run: a window of slots that moves down the track, the player at the near end of it.
    // With `rebaseEvery` the origin is shifted back by that many slots each time the window has
    // moved that far. Returns every coin laid, with the shifts taken out.
    const auto run = [&](std::size_t rebaseEvery, std::size_t& peak, std::size_t& allocations) {
        const std::vector<PlacedChunk> all = world.slots(kSlots + kWindow);
        std::vector<PlacedChunk> window(kWindow);
        ObstacleField obstacles = world.obstacles("jD.", {all.data(), 1});
        obstacles.reset(5);
        CollectibleField field = makeField(world, 5);
        std::set<std::tuple<long, long, long>> laid;
        float shift = 0.0F;
        peak = 0;
        allocations = 0;
        for (std::size_t first = 0; first < kSlots; ++first) {
            if (rebaseEvery != 0 && first != 0 && first % rebaseEvery == 0) {
                const float dz = ChunkPrefab::kLength * static_cast<float>(rebaseEvery);
                shift += dz;
                obstacles.rebaseOrigin(dz);
                field.rebaseOrigin(dz);
            }
            for (std::size_t i = 0; i < kWindow; ++i) {
                window[i] = all[first + i];
                window[i].zStart += shift;
            }
            obstacles.fill(window, kRun, 0.0F, 1.0F);
            const std::size_t before = g_allocations;
            field.fill(window, obstacles, kRun);
            const float playerZ = window.front().zEnd();
            field.tick(1.0F / 60.0F, playerZ);
            (void)field.collect(boxAround(math::Vec3(0.0F, 1.0F, playerZ)));
            allocations += g_allocations - before;
            obstacles.tick(0.0F, playerZ);
            peak = std::max(peak, field.liveCount());
            for (const auto& place : placesOf(field, shift)) {
                laid.insert(place);
            }
        }
        return laid;
    };

    std::size_t peak = 0;
    std::size_t allocations = 0;
    const auto plain = run(0, peak, allocations);

    SECTION("coins keep coming to the end of the run") {
        CHECK(plain.size() > 800);
        const long lastMetre = std::get<2>(*plain.begin()) / 1000; // the most negative z
        CHECK(lastMetre < -static_cast<long>((kSlots - 2) * 12));
    }
    SECTION("the pool is never full: one line at a time needs far less than kPoolSize") {
        CHECK(peak < CollectibleField::kPoolSize);
        CHECK(peak > 30);
    }
    SECTION("fill, tick and collect allocate nothing") {
        CHECK(allocations == 0);
    }
    SECTION("with a rebase every 40 slots the same coins are laid in the same places") {
        std::size_t rebasedPeak = 0;
        std::size_t rebasedAllocations = 0;
        const auto rebased = run(40, rebasedPeak, rebasedAllocations);
        CHECK(rebased == plain);
        CHECK(rebasedPeak == peak);
    }
}
