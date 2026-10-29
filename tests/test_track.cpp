// M2.3: game::Track, a ring of fixed chunk slots recycled to the front as the player runs
// toward -Z. Pure logic. Convention: a chunk covers [zStart, zStart + ChunkPrefab::kLength).

#include "game/chunk.hpp"
#include "game/generator.hpp"
#include "game/track.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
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
    CHECK(track.backZ() == 0.0F);          // [0, 12) is behind the player at z = 0
    CHECK(track.frontZ() == -kAhead * kL); // the farthest chunk
    CHECK(track.covers(0.0F));             // under the player
    CHECK(track.covers(kCameraBehind));    // under the camera
    CHECK(track.covers(kL - 0.01F));       // up to the back edge
    CHECK_FALSE(track.covers(kL));         // and not beyond it
    CHECK(track.covers(-kAhead * kL));     // the front chunk's far edge
    CHECK_FALSE(track.covers((-kAhead * kL) - 0.01F));
    CHECK(track.chunks().size() == Track::kChunkCount);
}

// ------------------------------------------------------------------ recycling
TEST_CASE("Track::update recycles the chunk behind once it is out of view", "[game][track]") {
    Track track;

    SECTION("nothing happens while the chunk behind is still within the margin") {
        CHECK(track.update(0.0F) == 0);
        CHECK(track.update(-kMargin + 0.1F) == 0);
        CHECK(track.backZ() == 0.0F);
        CHECK(track.frontZ() == -kAhead * kL);
    }
    SECTION("just past the margin the chunk behind moves to the front") {
        const float playerZ = -kMargin - 0.1F;
        CHECK(track.update(playerZ) == 1);
        CHECK(track.backZ() == -kL);                 // [-12, 0) is now the one behind
        CHECK(track.frontZ() == -(kAhead + 1) * kL); // the recycled slot is the new front
        CHECK(contiguous(track));
        CHECK(track.covers(playerZ + kCameraBehind));
        CHECK_FALSE(track.covers(5.0F)); // the old chunk behind is gone
        // Only one slot changed, and it is the slot that used to be at the back.
        const std::vector<float> starts = sortedStarts(track);
        CHECK(starts.front() == -(kAhead + 1) * kL);
        CHECK(starts.back() == -kL);
    }
    SECTION("the same again one chunk later, and nothing in between") {
        (void)track.update(-kMargin - 0.1F);
        CHECK(track.update(-kL - kMargin + 0.1F) == 0);
        CHECK(track.update(-kL - kMargin - 0.1F) == 1);
        CHECK(track.backZ() == -2.0F * kL);
        CHECK(track.frontZ() == -(kAhead + 2) * kL);
        CHECK(contiguous(track));
    }
    SECTION("a big jump recycles as many chunks as needed in one call") {
        const float playerZ = -250.0F;
        const int recycled = track.update(playerZ);
        CHECK(std::cmp_greater_equal(recycled, Track::kChunkCount));
        CHECK(contiguous(track));
        CHECK(track.covers(playerZ + kCameraBehind));
        CHECK(track.covers(playerZ));
        CHECK(track.covers(playerZ - (4.0F * kL)));
        // The chunk behind is the last one whose low edge is within the margin.
        CHECK(track.backZ() >= playerZ - kMargin);
        CHECK(track.backZ() < playerZ - kMargin + kL);
        // A second call at the same z is a no-op.
        CHECK(track.update(playerZ) == 0);
    }
    SECTION("moving backwards never recycles") {
        (void)track.update(-kMargin - 0.1F);
        CHECK(track.update(0.0F) == 0);
        CHECK(track.update(100.0F) == 0);
        CHECK(contiguous(track));
    }
}

TEST_CASE("Track::reset restores the initial layout after a long run", "[game][track]") {
    Track track;
    (void)track.update(-1000.0F);
    REQUIRE(track.frontZ() < -1000.0F);

    track.reset();
    const Track fresh;
    CHECK(sortedStarts(track) == sortedStarts(fresh));
    CHECK(track.backZ() == fresh.backZ());
    CHECK(track.frontZ() == fresh.frontZ());
}

// ------------------------------------------------------------------ done when
TEST_CASE("Ten minutes at 120 Hz: never a gap under the camera or ahead of the player",
          "[game][track]") {
    constexpr float kSpeed = 8.0F; // m/s, Game::kSpeed at M2.3
    constexpr float kDt = 1.0F / 120.0F;
    constexpr int kFrames = 10 * 60 * 120;
    constexpr float kLookAhead = 4.0F * kL; // at least four full chunks visible ahead

    Track track;
    double zExact = 0.0; // accumulate in double so the test measures the track, not float drift
    float z = 0.0F;
    int recycled = 0;
    float firstBadZ = 1.0F; // positive means "none"
    std::array<bool, 3> bad{};

    for (int frame = 0; frame < kFrames; ++frame) {
        zExact -= static_cast<double>(kSpeed) * static_cast<double>(kDt);
        z = static_cast<float>(zExact);
        const int n = track.update(z);
        recycled += n;
        const bool ok = track.covers(z + kCameraBehind) && track.covers(z) &&
                        track.covers(z - kLookAhead) && n <= 1 && contiguous(track);
        if (!ok && firstBadZ > 0.0F) {
            firstBadZ = z;
            bad = {track.covers(z + kCameraBehind), track.covers(z), track.covers(z - kLookAhead)};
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

ChunkPrefab named(std::string name, std::vector<std::string> tags) {
    ChunkPrefab c;
    c.name = std::move(name);
    c.tags = std::move(tags);
    c.placements.push_back(game::Placement{.assetName = "box",
                                           .position = {},
                                           .rotY = 0.0F,
                                           .scale = 1.0F,
                                           .kitAsset = nullptr,
                                           .meshId = std::nullopt});
    return c;
}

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

    SECTION("the geometry-only forms leave data null") {
        Track track;
        for (const PlacedChunk& c : track.chunks()) {
            CHECK(c.prefab == nullptr);
        }
        (void)track.update(-100.0F);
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
            expected.push_back(twin.nextChunk().name);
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
        CHECK(head->prefab->name == twin.nextChunk().name);
        CHECK(head->zStart == track.frontZ()); // it is the new front
        // Overall order along the track still matches the generator's output order.
        Generator again(all, 11);
        std::vector<std::string> expected;
        for (std::size_t i = 1; i <= Track::kChunkCount; ++i) {
            expected.push_back(again.nextChunk().name);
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
