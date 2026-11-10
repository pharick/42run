// M2.3: game::Track, a ring of fixed chunk slots recycled to the front as the player runs
// toward -Z. Pure logic. Convention: a chunk covers [zStart, zStart + ChunkPrefab::kLength).
// The track only moves with a Generator in hand, so the tests drive it with one over a single
// flat prefab; the ring's edges are read off chunks().

#include "game/chunk.hpp"
#include "game/generator.hpp"
#include "game/track.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

using game::ChunkLibrary;
using game::ChunkPrefab;
using game::Generator;
using game::PlacedChunk;
using game::Track;

namespace {

constexpr float kL = ChunkPrefab::kLength;
constexpr float kMargin = Track::kRecycleMargin;
constexpr float kCameraBehind = 3.0F; // the runner camera sits 3 m behind the player
constexpr float kAhead = static_cast<float>(Track::kChunkCount - 1); // chunks ahead at reset

std::vector<float> sortedStarts(const Track& track) {
    std::vector<float> starts;
    for (const PlacedChunk& c : track.chunks()) {
        starts.push_back(c.zStart);
    }
    std::ranges::sort(starts);
    return starts;
}

// The six slots must tile a single contiguous band with no gap and no overlap.
bool contiguous(const Track& track) {
    const std::vector<float> starts = sortedStarts(track);
    for (std::size_t i = 1; i < starts.size(); ++i) {
        if (std::fabs(starts[i] - starts[i - 1] - kL) > 1e-3F) {
            return false;
        }
    }
    return true;
}

// zStart of the nearest slot: the chunk behind the player.
float backZ(const Track& track) {
    return sortedStarts(track).back();
}

// zStart of the farthest slot.
float frontZ(const Track& track) {
    return sortedStarts(track).front();
}

// True when some slot contains `z`.
bool covers(const Track& track, float z) {
    return track.chunkAt(z) != nullptr;
}

ChunkPrefab named(std::string name, std::vector<std::string> tags) {
    ChunkPrefab c;
    c.name = std::move(name);
    c.tags = std::move(tags);
    c.placements.push_back(game::Placement{
        .assetName = "box", .position = {}, .rotY = 0.0F, .scale = 1.0F, .kitAsset = nullptr});
    return c;
}

// A generator over one flat prefab: what update() needs in hand to recycle a slot. The geometry
// tests do not care what it hands out. Not copyable: the pool points into the struct.
struct Filler {
    ChunkPrefab prefab = named("flat", {"filler"});
    std::vector<const ChunkPrefab*> pool{&prefab};
    Generator gen{pool, 1};

    Filler() = default;
    Filler(const Filler&) = delete;
    Filler& operator=(const Filler&) = delete;
    Filler(Filler&&) = delete;
    Filler& operator=(Filler&&) = delete;
    ~Filler() = default;
};

} // namespace

// ------------------------------------------------------------------ PlacedChunk
TEST_CASE("PlacedChunk covers [zStart, zStart + length)", "[game][track]") {
    const PlacedChunk chunk{.zStart = -24.0F};
    CHECK(chunk.zEnd() == -24.0F + kL);
    CHECK(chunk.contains(-24.0F));
    CHECK(chunk.contains(-13.0F));
    CHECK_FALSE(chunk.contains(-24.0F + kL)); // half-open: the next chunk owns this z
    CHECK_FALSE(chunk.contains(-24.1F));
}

// ------------------------------------------------------------------ layout
TEST_CASE("Track::reset lays one chunk behind the player and the rest ahead", "[game][track]") {
    const Track track;
    STATIC_CHECK(Track::kChunkCount >= 6);
    STATIC_CHECK(ChunkPrefab::kLength == 12.0F);
    STATIC_CHECK(Track::kRecycleMargin > kCameraBehind); // never recycle what the camera sees

    CHECK(contiguous(track));
    CHECK(backZ(track) == 0.0F);          // [0, 12) is behind the player at z = 0
    CHECK(frontZ(track) == -kAhead * kL); // the farthest chunk
    CHECK(covers(track, 0.0F));           // under the player
    CHECK(covers(track, kCameraBehind));  // under the camera
    CHECK(covers(track, kL - 0.01F));     // up to the back edge
    CHECK_FALSE(covers(track, kL));       // and not beyond it
    CHECK(covers(track, -kAhead * kL));   // the front chunk's far edge
    CHECK_FALSE(covers(track, (-kAhead * kL) - 0.01F));
    CHECK(track.chunks().size() == Track::kChunkCount);
}

// ------------------------------------------------------------------ recycling
TEST_CASE("Track::update recycles the chunk behind once it is out of view", "[game][track]") {
    Filler filler;
    Track track;

    SECTION("nothing happens while the chunk behind is still within the margin") {
        CHECK(track.update(0.0F, filler.gen) == 0);
        CHECK(track.update(-kMargin + 0.1F, filler.gen) == 0);
        CHECK(backZ(track) == 0.0F);
        CHECK(frontZ(track) == -kAhead * kL);
    }
    SECTION("just past the margin the chunk behind moves to the front") {
        const float playerZ = -kMargin - 0.1F;
        CHECK(track.update(playerZ, filler.gen) == 1);
        CHECK(backZ(track) == -kL);                 // [-12, 0) is now the one behind
        CHECK(frontZ(track) == -(kAhead + 1) * kL); // the recycled slot is the new front
        CHECK(contiguous(track));
        CHECK(covers(track, playerZ + kCameraBehind));
        CHECK_FALSE(covers(track, 5.0F)); // the old chunk behind is gone
        // Only one slot changed, and it is the slot that used to be at the back.
        const std::vector<float> starts = sortedStarts(track);
        CHECK(starts.front() == -(kAhead + 1) * kL);
        CHECK(starts.back() == -kL);
    }
    SECTION("the same again one chunk later, and nothing in between") {
        (void)track.update(-kMargin - 0.1F, filler.gen);
        CHECK(track.update(-kL - kMargin + 0.1F, filler.gen) == 0);
        CHECK(track.update(-kL - kMargin - 0.1F, filler.gen) == 1);
        CHECK(backZ(track) == -2.0F * kL);
        CHECK(frontZ(track) == -(kAhead + 2) * kL);
        CHECK(contiguous(track));
    }
    SECTION("a big jump recycles as many chunks as needed in one call") {
        const float playerZ = -250.0F;
        const int recycled = track.update(playerZ, filler.gen);
        CHECK(std::cmp_greater_equal(recycled, Track::kChunkCount));
        CHECK(contiguous(track));
        CHECK(covers(track, playerZ + kCameraBehind));
        CHECK(covers(track, playerZ));
        CHECK(covers(track, playerZ - (4.0F * kL)));
        // The chunk behind is the last one whose low edge is within the margin.
        CHECK(backZ(track) >= playerZ - kMargin);
        CHECK(backZ(track) < playerZ - kMargin + kL);
        // A second call at the same z is a no-op.
        CHECK(track.update(playerZ, filler.gen) == 0);
    }
    SECTION("moving backwards never recycles") {
        (void)track.update(-kMargin - 0.1F, filler.gen);
        CHECK(track.update(0.0F, filler.gen) == 0);
        CHECK(track.update(100.0F, filler.gen) == 0);
        CHECK(contiguous(track));
    }
}

TEST_CASE("Track::reset restores the initial layout after a long run", "[game][track]") {
    Filler filler;
    Track track;
    (void)track.update(-1000.0F, filler.gen);
    REQUIRE(frontZ(track) < -1000.0F);

    track.reset(filler.gen);
    const Track fresh; // the geometry of a track that never moved
    CHECK(sortedStarts(track) == sortedStarts(fresh));
    CHECK(backZ(track) == backZ(fresh));
    CHECK(frontZ(track) == frontZ(fresh));
}

// ------------------------------------------------------------------ done when
TEST_CASE("Ten minutes at 120 Hz: never a gap under the camera or ahead of the player",
          "[game][track]") {
    constexpr float kSpeed = 8.0F; // m/s, Game::kSpeed at M2.3
    constexpr float kDt = 1.0F / 120.0F;
    constexpr int kFrames = 10 * 60 * 120;
    constexpr float kLookAhead = 4.0F * kL; // at least four full chunks visible ahead

    Filler filler;
    Track track;
    double zExact = 0.0; // accumulate in double so the test measures the track, not float drift
    float z = 0.0F;
    int recycled = 0;
    float firstBadZ = 1.0F; // positive means "none"
    std::array<bool, 3> bad{};

    for (int frame = 0; frame < kFrames; ++frame) {
        zExact -= static_cast<double>(kSpeed) * static_cast<double>(kDt);
        z = static_cast<float>(zExact);
        const int n = track.update(z, filler.gen);
        recycled += n;
        const bool ok = covers(track, z + kCameraBehind) && covers(track, z) &&
                        covers(track, z - kLookAhead) && n <= 1 && contiguous(track);
        if (!ok && firstBadZ > 0.0F) {
            firstBadZ = z;
            bad = {covers(track, z + kCameraBehind), covers(track, z),
                   covers(track, z - kLookAhead)};
        }
    }

    INFO("first failure at z = " << firstBadZ << " (camera " << bad[0] << ", player " << bad[1]
                                 << ", look-ahead " << bad[2] << ")");
    CHECK(firstBadZ > 0.0F);
    // 4800 m / 12 m = 400 recycles, give or take the margin.
    CHECK(recycled >= 399);
    CHECK(recycled <= 401);
    CHECK_THAT(z, Catch::Matchers::WithinAbs(-4800.0, 0.5));
}

// ------------------------------------------------------------------ M2.5: chunk data in the slots
namespace {

// The slots in track order, nearest-behind first (the head), then toward -Z.
std::vector<std::string> namesTowardFront(const Track& track) {
    std::vector<const PlacedChunk*> slots;
    for (const PlacedChunk& c : track.chunks()) {
        slots.push_back(&c);
    }
    std::ranges::sort(
        slots, [](const PlacedChunk* a, const PlacedChunk* b) { return a->zStart > b->zStart; });
    std::vector<std::string> names;
    names.reserve(slots.size());
    for (const PlacedChunk* c : slots) {
        names.push_back(c->prefab != nullptr ? c->prefab->name : "<null>");
    }
    return names;
}

} // namespace

TEST_CASE("Track slots carry the generator's chunks in order", "[game][track]") {
    ChunkLibrary lib;
    lib.add(named("s", {"start"}));
    lib.add(named("a", {"filler"}));
    lib.add(named("b", {"filler"}));
    const std::vector<const ChunkPrefab*> pool = lib.withTag("start");
    std::vector<const ChunkPrefab*> all;
    for (const ChunkPrefab& c : lib.chunks()) {
        all.push_back(&c);
    }

    SECTION("a fresh track has the geometry and no data") {
        const Track track;
        for (const PlacedChunk& c : track.chunks()) {
            CHECK(c.prefab == nullptr);
        }
    }
    SECTION("reset(generator) fills every slot, nearest-behind first") {
        Generator gen(all, 11);
        Generator twin(all, 11);
        Track track;
        track.reset(gen);
        std::vector<std::string> expected;
        expected.reserve(Track::kChunkCount);
        for (std::size_t i = 0; i < Track::kChunkCount; ++i) {
            expected.push_back(twin.nextChunk().prefab->name);
        }
        CHECK(namesTowardFront(track) == expected);
        CHECK(expected[0] == "s"); // the start rule applies to the slot behind the player...
        CHECK(expected[1] == "s"); // ...and the one under it
        CHECK(gen.producedChunks() == static_cast<int>(Track::kChunkCount));
    }
    SECTION("update(z, generator) gives the recycled slot the next chunk") {
        Generator gen(all, 11);
        Generator twin(all, 11);
        Track track;
        track.reset(gen);
        for (std::size_t i = 0; i < Track::kChunkCount; ++i) {
            (void)twin.nextChunk();
        }
        const PlacedChunk* head =
            track.chunks().data(); // slot 0 is the one behind the player at reset
        REQUIRE(head->zStart == 0.0F);
        REQUIRE(track.update(-Track::kRecycleMargin - 0.1F, gen) == 1);
        REQUIRE(head->prefab != nullptr);
        CHECK(head->prefab->name == twin.nextChunk().prefab->name);
        CHECK(head->zStart == frontZ(track)); // it is the new front
        // Overall order along the track still matches the generator's output order.
        Generator again(all, 11);
        std::vector<std::string> expected;
        for (std::size_t i = 1; i <= Track::kChunkCount; ++i) {
            expected.push_back(again.nextChunk().prefab->name);
        }
        expected.erase(expected.begin()); // the first chunk was recycled away
        expected.push_back(head->prefab->name);
        CHECK(namesTowardFront(track) == expected);
    }
    SECTION("ten minutes with a generator: every slot always has data") {
        Generator gen(all, 3);
        Track track;
        track.reset(gen);
        float z = 0.0F;
        bool allHaveData = true;
        for (int frame = 0; frame < 10 * 60 * 120; ++frame) {
            z -= 8.0F / 120.0F;
            (void)track.update(z, gen);
            for (const PlacedChunk& c : track.chunks()) {
                allHaveData = allHaveData && c.prefab != nullptr;
            }
        }
        CHECK(allHaveData);
        CHECK(gen.producedChunks() >= 400 + static_cast<int>(Track::kChunkCount));
    }
}

// ------------------------------------------------------------------ M3.2: floor height
namespace {

// A prefab with a floor profile: exitY reached over [rampZ, rampZ - rampLength], or a step when
// the length is 0. Tagged start so the generator's opening rule is always satisfiable.
ChunkPrefab profiled(std::string name, float exitY, float rampZ = 0.0F, float rampLength = 0.0F) {
    ChunkPrefab c = named(std::move(name), {"start", "filler"});
    c.exitY = exitY;
    c.rampZ = rampZ;
    c.rampLength = rampLength;
    return c;
}

// The slots from the one behind the player toward the front (descending zStart).
std::vector<const PlacedChunk*> slotsTowardFront(const Track& track) {
    std::vector<const PlacedChunk*> slots;
    for (const PlacedChunk& c : track.chunks()) {
        slots.push_back(&c);
    }
    std::ranges::sort(
        slots, [](const PlacedChunk* a, const PlacedChunk* b) { return a->zStart > b->zStart; });
    return slots;
}

// Each slot's baseY is the previous slot's baseY plus its prefab's exitY (0 without a prefab).
bool elevationChains(const Track& track) {
    const std::vector<const PlacedChunk*> slots = slotsTowardFront(track);
    for (std::size_t i = 1; i < slots.size(); ++i) {
        const float exitY = slots[i - 1]->prefab != nullptr ? slots[i - 1]->prefab->exitY : 0.0F;
        if (std::fabs(slots[i]->baseY - (slots[i - 1]->baseY + exitY)) > 1e-4F) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("PlacedChunk::floorAt adds baseY to the prefab's profile", "[game][track]") {
    SECTION("without a prefab the floor is flat at baseY") {
        const PlacedChunk slot{.zStart = -24.0F, .baseY = 2.0F};
        CHECK(slot.floorAt(-24.0F) == 2.0F);
        CHECK(slot.floorAt(-30.0F) == 2.0F);
        CHECK(slot.floorAt(-35.9F) == 2.0F);
    }
    SECTION("with the stairs profile the ramp is in world coordinates") {
        // The slot covers [-24, -12): the player enters at zEnd() = -12, where local z is 0.
        const ChunkPrefab stairs = profiled("stairs", 1.0F, -4.0F, 2.0F);
        const PlacedChunk slot{.zStart = -24.0F, .baseY = 2.0F, .prefab = &stairs};
        REQUIRE(slot.zEnd() == -12.0F);
        CHECK(slot.floorAt(-12.0F) == 2.0F); // entry edge, local 0
        CHECK(slot.floorAt(-15.9F) == 2.0F); // flat before the ramp
        CHECK(slot.floorAt(-16.0F) == 2.0F); // local -4, ramp start
        CHECK_THAT(slot.floorAt(-17.0F), Catch::Matchers::WithinAbs(2.5, 1e-6));
        CHECK(slot.floorAt(-18.0F) == 3.0F); // local -6, ramp end
        CHECK(slot.floorAt(-23.9F) == 3.0F); // up to the far edge
    }
}

TEST_CASE("Track::floorAt: a track of flat chunks is flat at 0", "[game][track]") {
    Filler filler;
    Track track;
    for (const PlacedChunk& c : track.chunks()) {
        CHECK(c.baseY == 0.0F);
    }
    for (const float z : {12.0F, 0.0F, -0.5F, -30.0F, -59.9F}) {
        CHECK(track.floorAt(z) == 0.0F);
    }
    CHECK(track.floorAt(-1000.0F) == 0.0F); // outside the ring: 0, not a crash
    (void)track.update(-200.0F, filler.gen);
    CHECK(elevationChains(track));
    CHECK(track.floorAt(-200.0F) == 0.0F);
}

TEST_CASE("Track accumulates baseY from each slot's exitY", "[game][track]") {
    ChunkLibrary lib;
    lib.add(profiled("step_up", 1.0F)); // a 1 m step at the far edge, no ramp
    std::vector<const ChunkPrefab*> pool;
    for (const ChunkPrefab& c : lib.chunks()) {
        pool.push_back(&c);
    }

    SECTION("reset(generator): slot i sits i metres up") {
        Generator gen(pool, 1);
        Track track;
        track.reset(gen);
        const std::vector<const PlacedChunk*> slots = slotsTowardFront(track);
        REQUIRE(slots.size() == Track::kChunkCount);
        for (std::size_t i = 0; i < slots.size(); ++i) {
            INFO("slot " << i);
            CHECK(slots[i]->zStart == -(static_cast<float>(i) * kL));
            CHECK(slots[i]->baseY == static_cast<float>(i));
        }
        // Slot 0 covers [0, 12) behind the player; its step is at z = 0, so the player at z < 0
        // already stands one metre up, in slot 1.
        CHECK(track.floorAt(6.0F) == 0.0F);
        CHECK(track.floorAt(-0.5F) == 1.0F);
        CHECK(track.floorAt(-11.9F) == 1.0F); // a step: flat right up to the far edge...
        CHECK(track.floorAt(-12.0F) == 1.0F); // ...which is still this slot's (contains is
        CHECK(track.floorAt(-12.1F) == 2.0F); // [zStart, zEnd)), then the next slot's level
        CHECK(track.floorAt(-23.9F) == 2.0F);
        CHECK(track.floorAt(-59.9F) == 5.0F);
    }
    SECTION("update(z, generator): the recycled slot continues from the front slot") {
        Generator gen(pool, 1);
        Track track;
        track.reset(gen);
        const float frontBefore = frontZ(track);
        REQUIRE(track.update(-kMargin - 0.1F, gen) == 1);
        const PlacedChunk* front = track.chunkAt(frontBefore - 1.0F);
        REQUIRE(front != nullptr);
        CHECK(front->zStart == frontBefore - kL);
        CHECK(front->baseY == static_cast<float>(Track::kChunkCount));
        CHECK(elevationChains(track));
    }
    SECTION("a long walk: the floor under z counts the steps passed") {
        Generator gen(pool, 1);
        Track track;
        track.reset(gen);
        for (int n = 1; n <= 500; ++n) {
            const float z = -(static_cast<float>(n) * kL) - 1.0F; // 1 m into slot n + 1
            (void)track.update(z, gen);
            INFO("chunk " << n);
            REQUIRE(track.floorAt(z) == static_cast<float>(n + 1));
        }
        CHECK(elevationChains(track));
    }
    SECTION("reset(generator) after a long run starts the elevation over at 0") {
        Generator gen(pool, 1);
        Track track;
        track.reset(gen);
        (void)track.update(-20.0F * kL, gen);
        REQUIRE(track.chunks()[0].baseY > 0.0F);
        track.reset(gen);
        CHECK(track.chunks()[0].zStart == 0.0F);
        CHECK(track.chunks()[0].baseY == 0.0F);
        CHECK(track.chunks()[0].prefab != nullptr);
        CHECK(elevationChains(track));
        CHECK(track.floorAt(6.0F) == 0.0F);
        CHECK(track.floorAt(-0.5F) == 1.0F);
        CHECK(track.floorAt(-12.5F) == 2.0F);
    }
}

TEST_CASE("Track::floorAt is continuous across chunk edges with ramps up and down",
          "[game][track]") {
    ChunkLibrary lib;
    lib.add(profiled("flat", 0.0F));
    lib.add(profiled("stairs", 1.0F, -4.0F, 2.0F));
    lib.add(profiled("stairs_down", -1.0F, -6.0F, 2.0F));
    std::vector<const ChunkPrefab*> pool;
    for (const ChunkPrefab& c : lib.chunks()) {
        pool.push_back(&c);
    }
    Generator gen(pool, 7);
    Track track;
    track.reset(gen);
    CHECK(elevationChains(track));

    // Walk ten minutes at 8 m/s, 120 Hz. At every frame the chain holds, the floor is continuous
    // across every edge inside the ring, and the slope never exceeds the stairs' 0.5.
    float z = 0.0F;
    bool chained = true;
    bool continuous = true;
    float worstSlope = 0.0F;
    float minFloor = 0.0F;
    float maxFloor = 0.0F;
    const float dz = 8.0F / 120.0F;
    float lastFloor = track.floorAt(0.0F);
    for (int frame = 0; frame < 10 * 60 * 120; ++frame) {
        z -= dz;
        (void)track.update(z, gen);
        chained = chained && elevationChains(track);
        const float floor = track.floorAt(z);
        worstSlope = std::max(worstSlope, std::fabs(floor - lastFloor) / dz);
        lastFloor = floor;
        minFloor = std::min(minFloor, floor);
        maxFloor = std::max(maxFloor, floor);
        for (const PlacedChunk& c : track.chunks()) {
            if (track.chunkAt(c.zStart - 0.001F) != nullptr) { // the slot ahead is in the ring
                continuous = continuous && std::fabs(track.floorAt(c.zStart - 0.001F) -
                                                     track.floorAt(c.zStart + 0.001F)) < 0.01F;
            }
        }
    }
    CHECK(chained);
    CHECK(continuous);
    CHECK_THAT(worstSlope, Catch::Matchers::WithinAbs(0.5, 0.01));
    CHECK(maxFloor - minFloor > 1.0F); // the walk did go up and down
}

// ------------------------------------------------------------------ Track::chunkAt
TEST_CASE("Track::chunkAt returns the slot containing z, or null", "[game][track]") {
    const Track track; // slots at 0, -12, ..., -96 covering [-96, 12)
    REQUIRE(track.chunkAt(0.0F) != nullptr);
    CHECK(track.chunkAt(0.0F)->zStart == 0.0F);
    CHECK(track.chunkAt(11.99F)->zStart == 0.0F);
    CHECK(track.chunkAt(-0.01F)->zStart == -12.0F);
    CHECK(track.chunkAt(-12.0F)->zStart == -12.0F);
    CHECK(track.chunkAt(-12.0F - kL)->zStart == -24.0F);
    CHECK(track.chunkAt(frontZ(track))->zStart == frontZ(track));
    CHECK(track.chunkAt(12.0F) == nullptr);
    CHECK(track.chunkAt(frontZ(track) - 0.01F) == nullptr);

    // Neighbours: the slot one chunk length ahead of z is the next one toward -z.
    const float z = -5.0F;
    const PlacedChunk* current = track.chunkAt(z);
    const PlacedChunk* next = track.chunkAt(z - kL);
    REQUIRE(current != nullptr);
    REQUIRE(next != nullptr);
    CHECK(next->zStart == current->zStart - kL);
}

// ------------------------------------------------------------------ M3.7b: light level per slot
TEST_CASE("Track slots carry the pick's light level next to the prefab", "[game][track]") {
    ChunkLibrary lib;
    lib.add(named("yard", {"kit", "outdoor"}));
    lib.add(named("room", {"kit"}));
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");

    SECTION("a fresh track is at full brightness") {
        const Track track;
        for (const PlacedChunk& c : track.chunks()) {
            CHECK(c.lightLevel == 1.0F);
        }
    }
    SECTION("reset and recycle both copy the level from the generator's pick") {
        Generator gen(pool, 8);
        Generator twin(pool, 8);
        Track track;
        track.reset(gen);
        for (const PlacedChunk& c : track.chunks()) { // ring order is fill order at reset
            const game::ChunkPick pick = twin.nextChunk();
            CHECK(c.prefab == pick.prefab);
            CHECK(c.lightLevel == pick.lightLevel);
        }

        // 600 m one metre at a time: at most one recycle per step, and the new front slot takes
        // the twin's next pick, level included. Three levels over fifty picks: not all the same.
        std::set<float> levels;
        for (int metre = 1; metre < 600; ++metre) {
            if (track.update(-static_cast<float>(metre), gen) == 0) {
                continue;
            }
            const game::ChunkPick pick = twin.nextChunk();
            const PlacedChunk* front = track.chunkAt(frontZ(track));
            REQUIRE(front != nullptr);
            CHECK(front->prefab == pick.prefab);
            CHECK(front->lightLevel == pick.lightLevel);
            levels.insert(front->lightLevel);
        }
        CHECK(levels.size() > 1);
    }
}

// ------------------------------------------------------------------ M4.5: origin rebase
TEST_CASE("Track::rebaseOrigin shifts every slot's zStart and nothing else",
          "[game][track][rebase]") {
    constexpr float kShift = 40.0F * kL;
    Filler filler;
    Track track;
    track.reset(filler.gen);
    for (int halfMetres = 0; halfMetres < 1000; ++halfMetres) {
        (void)track.update(-0.5F * static_cast<float>(halfMetres), filler.gen);
    }
    const std::array<PlacedChunk, Track::kChunkCount> before = [&] {
        std::array<PlacedChunk, Track::kChunkCount> out{};
        std::ranges::copy(track.chunks(), out.begin());
        return out;
    }();
    const PlacedChunk* under = track.chunkAt(-500.0F);
    REQUIRE(under != nullptr);

    track.rebaseOrigin(kShift);

    for (std::size_t i = 0; i < Track::kChunkCount; ++i) {
        const PlacedChunk& now = track.chunks()[i];
        CHECK(now.zStart == before[i].zStart + kShift); // whole metres: exact
        CHECK(now.baseY == before[i].baseY);
        CHECK(now.lightLevel == before[i].lightLevel);
        CHECK(now.prefab == before[i].prefab);
    }
    CHECK(contiguous(track));
    CHECK(track.chunkAt(-500.0F + kShift) == under); // the same slot, found at the shifted z
    CHECK(track.chunkAt(-500.0F) == nullptr);        // the old coordinates are off the ring
    CHECK(track.floorAt(-500.0F + kShift) == 0.0F);
    CHECK(std::fabs(std::fmod(frontZ(track), kL)) == 0.0F); // still on the 12 m grid
}

TEST_CASE("A rebased Track recycles like one that never moved", "[game][track][rebase]") {
    constexpr float kShift = 40.0F * kL;
    Filler plainFiller;
    Filler movedFiller;
    Track plain;
    Track moved;
    plain.reset(plainFiller.gen);
    moved.reset(movedFiller.gen);

    float shift = 0.0F; // what `moved` has been rebased by so far
    int rebases = 0;
    int mismatches = 0;
    for (int quarterMetres = 0; quarterMetres < 8000; ++quarterMetres) {
        const float z = -0.25F * static_cast<float>(quarterMetres);
        const int a = plain.update(z, plainFiller.gen);
        const int b = moved.update(z + shift, movedFiller.gen);
        mismatches += a == b ? 0 : 1;
        if (-(z + shift) >= kShift) { // what Game::rebaseIfFar asks
            moved.rebaseOrigin(kShift);
            shift += kShift;
            ++rebases;
        }
        for (std::size_t i = 0; i < Track::kChunkCount; ++i) {
            const PlacedChunk& p = plain.chunks()[i];
            const PlacedChunk& m = moved.chunks()[i];
            const bool same = m.zStart == p.zStart + shift && m.baseY == p.baseY &&
                              m.lightLevel == p.lightLevel &&
                              (m.prefab != nullptr) == (p.prefab != nullptr);
            mismatches += same ? 0 : 1;
        }
        mismatches += covers(moved, z + shift) && covers(moved, z + shift - 80.0F) ? 0 : 1;
    }
    CHECK(rebases == 4);
    CHECK(mismatches == 0);
    CHECK(frontZ(moved) > -kShift - (kAhead * kL) - kL); // the ring stays near the origin
}
