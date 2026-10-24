// M2.3: game::Track, a ring of fixed chunk slots recycled to the front as the player runs
// toward -Z. Pure logic. Convention: a chunk covers [zStart, zStart + kChunkLength).

#include "game/track.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

using game::Chunk;
using game::Track;

namespace {

constexpr float kL = Track::kChunkLength;
constexpr float kMargin = Track::kRecycleMargin;
constexpr float kCameraBehind = 3.0F; // the runner camera sits 3 m behind the player
constexpr float kAhead = static_cast<float>(Track::kChunkCount - 1); // chunks ahead at reset

std::vector<float> sortedStarts(const Track& track) {
    std::vector<float> starts;
    for (const Chunk& c : track.chunks()) {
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

// ------------------------------------------------------------------ Chunk
TEST_CASE("Chunk covers [zStart, zStart + length)", "[game][track]") {
    const Chunk chunk{.zStart = -24.0F};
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
    STATIC_CHECK(Track::kChunkLength == 12.0F);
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
