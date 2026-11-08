// M2.5: game::ChunkLibrary (owns the prefabs) and game::Generator (seeded, rule-filtered picks).
// Pure logic on hand-built chunks, plus the real assets/chunks/ directory for the library.
// M3.6 dropped the start tag and the easy share: every kit chunk is obstacle-free now and the
// opening lives in ObstacleField. Two rules are left: the first flatStart picks are flat chunks
// (exitY == 0), so a run begins on level floor, and a feature chunk never follows another.
// M3.7b: every pick also carries a light level, 1 for outdoor chunks and the flat-start picks,
// otherwise one of GeneratorTuning::lightLevels, drawn from the same seeded stream.

#include "game/chunk.hpp"
#include "game/generator.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/fixtures.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using game::ChunkLibrary;
using game::ChunkPrefab;
using game::Generator;
using game::GeneratorTuning;

namespace {

ChunkPrefab chunk(std::string name, std::vector<std::string> tags) {
    ChunkPrefab c;
    c.name = std::move(name);
    c.tags = std::move(tags);
    c.placements.push_back(game::Placement{
        .assetName = "box", .position = {}, .rotY = 0.0F, .scale = 1.0F, .kitAsset = nullptr});
    return c;
}

// The M2 cube set: two plain fillers (one still carries the old `start` label), one feature.
ChunkLibrary cubeLibrary() {
    ChunkLibrary lib;
    lib.add(chunk("cube_empty", {"cube", "filler", "start"}));
    lib.add(chunk("cube_slalom", {"cube", "filler"}));
    lib.add(chunk("cube_wall", {"cube", "feature"}));
    return lib;
}

std::vector<std::string> sequence(Generator& g, int n) {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back(g.nextChunk().prefab->name);
    }
    return out;
}

} // namespace

// ------------------------------------------------------------------ library
TEST_CASE("ChunkLibrary finds by name and filters by tag", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    CHECK(lib.chunks().size() == 3);

    REQUIRE(lib.find("cube_wall") != nullptr);
    CHECK(lib.find("cube_wall")->hasTag("feature"));
    CHECK(lib.find("nope") == nullptr);

    const std::vector<const ChunkPrefab*> cube = lib.withTag("cube");
    CHECK(cube.size() == 3);
    CHECK(lib.withTag("start").size() == 1);
    CHECK(lib.withTag("start")[0]->name == "cube_empty");
    CHECK(lib.withTag("kitchen").empty());
    // Pointers refer into the library, not to copies.
    CHECK(cube[0] == lib.chunks().data());
}

TEST_CASE("ChunkLibrary::loadDirectory reads assets/chunks in name order",
          "[game][generator][assets]") {
    const fs::path dir = fs::path(platform::fs::assetRoot()) / "chunks";
    ChunkLibrary lib;
    REQUIRE(lib.loadDirectory(dir));
    CHECK(lib.chunks().size() == 9);

    // Sorted by file name, so a seed means the same sequence on every machine.
    std::vector<std::string> names;
    for (const ChunkPrefab& c : lib.chunks()) {
        names.push_back(c.name);
    }
    CHECK(std::ranges::is_sorted(names));

    CHECK(lib.withTag("cube").empty());          // the fixtures live under tests/
    CHECK(lib.withTag("kit").size() == 9);       // every chunk the game ships
    CHECK(lib.withTag("start").size() == 2);     // entrance and straight
    CHECK(lib.withTag("feature").size() == 1);   // thai_area
    CHECK(lib.withTag("elevation").size() == 2); // stairs and stairs_down
    REQUIRE(lib.find("stairs") != nullptr);
    CHECK(lib.find("stairs")->exitY == 1.0F);
    REQUIRE(lib.find("stairs_down") != nullptr);
    CHECK(lib.find("stairs_down")->exitY == -1.0F);

    SECTION("a missing directory fails instead of throwing") {
        ChunkLibrary empty;
        CHECK_FALSE(empty.loadDirectory(dir / "does_not_exist"));
        CHECK(empty.chunks().empty());
    }
    SECTION("a directory without chunks fails") {
        ChunkLibrary empty;
        CHECK_FALSE(empty.loadDirectory(fs::path(platform::fs::assetRoot()) / "shaders"));
    }
    SECTION("the fixtures directory loads the same way: three cube chunks, none tagged kit") {
        ChunkLibrary cubes;
        REQUIRE(cubes.loadDirectory(fixtures::root() / "chunks"));
        CHECK(cubes.chunks().size() == 3);
        CHECK(cubes.withTag("cube").size() == 3);
        CHECK(cubes.withTag("kit").empty());
        CHECK(cubes.withTag("start").size() == 1);   // cube_empty
        CHECK(cubes.withTag("feature").size() == 1); // cube_wall
    }
}

// ------------------------------------------------------------------ determinism
TEST_CASE("The same seed gives the same sequence; a different seed does not", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("cube");

    Generator a(pool, 42);
    Generator b(pool, 42);
    const std::vector<std::string> sa = sequence(a, 1000);
    const std::vector<std::string> sb = sequence(b, 1000);
    CHECK(sa == sb);
    CHECK(a.seed() == 42);
    CHECK(a.producedChunks() == 1000);

    Generator c(pool, 43);
    CHECK(sequence(c, 1000) != sa);

    SECTION("reset with the original seed replays it") {
        a.reset(42);
        CHECK(a.producedChunks() == 0);
        CHECK(sequence(a, 1000) == sa);
    }
    SECTION("std::mt19937 is standardised: the first draw for seed 5489 is fixed") {
        // This pins the picking formula (rng() % n) across platforms: with n = 3 the first
        // pick for seed 5489 must be the same everywhere.
        Generator g(pool, 5489);
        const std::string first = g.nextChunk().prefab->name;
        // mt19937's first output for 5489 is 3499211612; 3499211612 % 3 == 2 -> cube_wall
        CHECK(first == "cube_wall");
    }
}

// ------------------------------------------------------------------ rules
namespace {

// Two flat chunks and both staircases: what the flat-start rule tells apart.
ChunkLibrary stairsLibrary() {
    ChunkLibrary lib;
    lib.add(chunk("flat_a", {"kit"}));
    lib.add(chunk("flat_b", {"kit"}));
    ChunkPrefab up = chunk("up", {"kit"});
    up.exitY = 1.0F;
    lib.add(std::move(up));
    ChunkPrefab down = chunk("down", {"kit"});
    down.exitY = -1.0F;
    lib.add(std::move(down));
    return lib;
}

} // namespace

TEST_CASE("The first flatStart picks after every reset are flat chunks", "[game][generator]") {
    const ChunkLibrary lib = stairsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");
    STATIC_CHECK(GeneratorTuning{}.flatStart == 3);
    STATIC_CHECK(Generator::kFeatureTag == "feature");

    // The slot behind the start line, the one under the player and the one ahead: with all
    // three flat the spawn floor is 0 and the first 24 m have no ramp.
    std::set<std::string> first;
    for (std::uint32_t seed = 1; seed <= 60; ++seed) {
        Generator g(pool, seed);
        INFO("seed " << seed);
        const ChunkPrefab& a = *g.nextChunk().prefab;
        first.insert(a.name);
        CHECK(a.exitY == 0.0F);
        CHECK(g.nextChunk().prefab->exitY == 0.0F);
        CHECK(g.nextChunk().prefab->exitY == 0.0F);
        (void)sequence(g, 50);
        g.reset(seed + 1);
        CHECK(g.nextChunk().prefab->exitY == 0.0F);
        CHECK(g.nextChunk().prefab->exitY == 0.0F);
        CHECK(g.nextChunk().prefab->exitY == 0.0F);
    }
    CHECK(first == std::set<std::string>{"flat_a", "flat_b"}); // no tag picks the opener

    SECTION("after the phase the staircases come up like everything else") {
        Generator g(pool, 2024);
        (void)sequence(g, 3);
        std::map<std::string, int> counts;
        for (int i = 0; i < 4000; ++i) {
            ++counts[g.nextChunk().prefab->name];
        }
        CHECK(counts.size() == 4);
        for (const auto& [name, n] : counts) {
            INFO(name);
            CHECK(n > 700); // uniform over the four
        }
    }
    SECTION("flatStart is configurable, including zero") {
        Generator five(pool, 99, GeneratorTuning{.flatStart = 5});
        for (int i = 0; i < 5; ++i) {
            CHECK(five.nextChunk().prefab->exitY == 0.0F);
        }
        bool stairsFirst = false;
        for (std::uint32_t seed = 1; seed <= 60 && !stairsFirst; ++seed) {
            Generator none(pool, seed, GeneratorTuning{.flatStart = 0});
            stairsFirst = none.nextChunk().prefab->exitY != 0.0F;
        }
        CHECK(stairsFirst); // no phase: a staircase may open the run
    }
    SECTION("the flat phase and the feature rule hold together") {
        ChunkLibrary mixed;
        mixed.add(chunk("flat_feature", {"kit", "feature"}));
        mixed.add(chunk("flat_plain", {"kit"}));
        ChunkPrefab ramp = chunk("ramp_feature", {"kit", "feature"});
        ramp.exitY = 1.0F;
        mixed.add(std::move(ramp));
        const std::vector<const ChunkPrefab*> mixedPool = mixed.withTag("kit");
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            Generator g(mixedPool, seed);
            bool previousFeature = false;
            for (int i = 0; i < 30; ++i) {
                const ChunkPrefab& c = *g.nextChunk().prefab;
                if (i < 3) {
                    CHECK(c.exitY == 0.0F);
                }
                CHECK_FALSE((previousFeature && c.hasTag("feature")));
                previousFeature = c.hasTag("feature");
            }
        }
    }
}

TEST_CASE("Never two feature chunks in a row, and everything else gets used", "[game][generator]") {
    ChunkLibrary lib = cubeLibrary();
    lib.add(chunk("cube_pit", {"cube", "feature"})); // two features make the rule meaningful
    const std::vector<const ChunkPrefab*> pool = lib.withTag("cube");

    Generator g(pool, 2024);
    std::map<std::string, int> counts;
    bool previousFeature = false;
    int violations = 0;
    for (int i = 0; i < 10000; ++i) {
        const ChunkPrefab& c = *g.nextChunk().prefab;
        ++counts[c.name];
        const bool feature = c.hasTag("feature");
        violations += (feature && previousFeature) ? 1 : 0;
        previousFeature = feature;
    }
    CHECK(violations == 0);
    CHECK(counts.size() == 4);
    for (const auto& [name, n] : counts) {
        INFO(name);
        CHECK(n > 500); // uniform among the allowed candidates: nothing starves
    }
}

TEST_CASE("Rules that cannot be met fall back to the whole pool instead of failing",
          "[game][generator]") {
    SECTION("only feature chunks: adjacency cannot be avoided, so it is allowed") {
        ChunkLibrary lib;
        lib.add(chunk("f1", {"feature"}));
        lib.add(chunk("f2", {"feature"}));
        const std::vector<const ChunkPrefab*> pool = lib.withTag("feature");
        Generator g(pool, 1);
        for (int i = 0; i < 20; ++i) {
            CHECK(g.nextChunk().prefab->hasTag("feature"));
        }
    }
    SECTION("only staircases: the flat start cannot be met, so the pool is used as it is") {
        ChunkLibrary lib;
        ChunkPrefab up = chunk("up", {"kit"});
        up.exitY = 1.0F;
        lib.add(std::move(up));
        ChunkPrefab down = chunk("down", {"kit"});
        down.exitY = -1.0F;
        lib.add(std::move(down));
        const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");
        Generator g(pool, 1);
        std::set<std::string> seen;
        for (int i = 0; i < 40; ++i) {
            seen.insert(g.nextChunk().prefab->name);
        }
        CHECK(seen.size() == 2);
    }
    SECTION("a single-chunk pool just repeats it") {
        ChunkLibrary lib;
        lib.add(chunk("only", {"cube"}));
        const std::vector<const ChunkPrefab*> pool = lib.withTag("cube");
        Generator g(pool, 1);
        CHECK(sequence(g, 5) == std::vector<std::string>(5, "only"));
    }
}

// ------------------------------------------------------------------ M3.7b: light levels
namespace {

// A yard (outdoor, always sunlit) and two rooms.
ChunkLibrary roomsLibrary() {
    ChunkLibrary lib;
    lib.add(chunk("yard", {"kit", "outdoor"}));
    lib.add(chunk("room_a", {"kit"}));
    lib.add(chunk("room_b", {"kit"}));
    return lib;
}

std::vector<float> lightLevels(Generator& g, int n) {
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back(g.nextChunk().lightLevel);
    }
    return out;
}

} // namespace

TEST_CASE("Every pick carries a light level: full outdoors and at the start, else a level",
          "[game][generator]") {
    const ChunkLibrary lib = roomsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");
    STATIC_CHECK(Generator::kOutdoorTag == "outdoor");
    STATIC_CHECK(GeneratorTuning{}.lightLevels == std::array<float, 3>{1.0F, 0.55F, 0.25F});
    constexpr std::array<float, 3> kLevels{1.0F, 0.55F, 0.25F};

    SECTION("the first flatStart picks are full, whatever the seed") {
        for (std::uint32_t seed = 1; seed <= 60; ++seed) {
            Generator g(pool, seed);
            INFO("seed " << seed);
            CHECK(lightLevels(g, 3) == std::vector<float>(3, 1.0F));
        }
    }
    SECTION("outdoor picks are full; indoor picks come from the levels and every level occurs") {
        Generator g(pool, 2024);
        (void)sequence(g, 3);
        std::set<float> indoor;
        for (int i = 0; i < 3000; ++i) {
            const game::ChunkPick pick = g.nextChunk();
            INFO(pick.prefab->name << " at pick " << i);
            if (pick.prefab->hasTag("outdoor")) {
                CHECK(pick.lightLevel == 1.0F);
            } else {
                CHECK(std::ranges::find(kLevels, pick.lightLevel) != kLevels.end());
                indoor.insert(pick.lightLevel);
            }
        }
        CHECK(indoor.size() == 3);
    }
    SECTION("the levels are configurable: one level makes every room the same") {
        Generator g(pool, 7, GeneratorTuning{.lightLevels = {0.5F, 0.5F, 0.5F}});
        (void)sequence(g, 3);
        for (int i = 0; i < 200; ++i) {
            const game::ChunkPick pick = g.nextChunk();
            CHECK(pick.lightLevel == (pick.prefab->hasTag("outdoor") ? 1.0F : 0.5F));
        }
    }
    SECTION("the same seed replays the levels; reset does too") {
        Generator a(pool, 99);
        Generator b(pool, 99);
        const std::vector<float> la = lightLevels(a, 500);
        CHECK(la == lightLevels(b, 500));
        a.reset(99);
        CHECK(lightLevels(a, 500) == la);
        Generator c(pool, 100);
        CHECK(lightLevels(c, 500) != la);
    }
    SECTION("one RNG draw per pick: the chunk sequence does not depend on the light rules") {
        // If the outdoor or flat-start shortcut skipped the draw, the sequences would part at the
        // first outdoor pick. The second library is the same three names with no outdoor tag.
        ChunkLibrary untaggedLib;
        untaggedLib.add(chunk("yard", {"kit"}));
        untaggedLib.add(chunk("room_a", {"kit"}));
        untaggedLib.add(chunk("room_b", {"kit"}));
        const std::vector<const ChunkPrefab*> untaggedPool = untaggedLib.withTag("kit");
        Generator tagged(pool, 5);
        Generator untagged(untaggedPool, 5);
        Generator noStart(pool, 5, GeneratorTuning{.flatStart = 0});
        const std::vector<std::string> expected = sequence(tagged, 500);
        CHECK(sequence(untagged, 500) == expected);
        CHECK(sequence(noStart, 500) == expected);
    }
    SECTION("a flatStart of zero leaves the opening to the rules") {
        bool dimOpening = false;
        for (std::uint32_t seed = 1; seed <= 60 && !dimOpening; ++seed) {
            Generator g(pool, seed, GeneratorTuning{.flatStart = 0});
            dimOpening = g.nextChunk().lightLevel != 1.0F;
        }
        CHECK(dimOpening);
    }
}

// ------------------------------------------------------------------ no allocation
TEST_CASE("Generator::setTuning: the next picks follow the new rules, the history stays",
          "[game][generator]") {
    const ChunkLibrary lib = roomsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");

    SECTION("new light levels from the next pick; a reset keeps them") {
        Generator g(pool, 7);
        (void)sequence(g, 3); // past the flat start
        g.setTuning(GeneratorTuning{.lightLevels = {0.5F, 0.5F, 0.5F}});
        for (int i = 0; i < 100; ++i) {
            const game::ChunkPick pick = g.nextChunk();
            CHECK(pick.lightLevel == (pick.prefab->hasTag("outdoor") ? 1.0F : 0.5F));
        }
        g.reset(8);
        (void)sequence(g, 3);
        for (int i = 0; i < 100; ++i) {
            const game::ChunkPick pick = g.nextChunk();
            CHECK(pick.lightLevel == (pick.prefab->hasTag("outdoor") ? 1.0F : 0.5F));
        }
    }
    SECTION("the chunk sequence is the same as with the rules from the start") {
        Generator fromStart(pool, 11, GeneratorTuning{.lightLevels = {0.5F, 0.5F, 0.5F}});
        Generator switched(pool, 11);
        switched.setTuning(GeneratorTuning{.lightLevels = {0.5F, 0.5F, 0.5F}});
        CHECK(sequence(fromStart, 40) == sequence(switched, 40));
    }
    SECTION("a longer flat start counts from the picks already made") {
        const ChunkLibrary stairs = stairsLibrary();
        const std::vector<const ChunkPrefab*> stairPool = stairs.withTag("kit");
        for (std::uint32_t seed = 1; seed <= 30; ++seed) {
            Generator g(stairPool, seed);
            INFO("seed " << seed);
            (void)sequence(g, 3);
            CHECK(g.producedChunks() == 3);
            g.setTuning(GeneratorTuning{.flatStart = 6});
            CHECK(g.nextChunk().prefab->exitY == 0.0F);
            CHECK(g.nextChunk().prefab->exitY == 0.0F);
            CHECK(g.nextChunk().prefab->exitY == 0.0F);
        }
    }
}

TEST_CASE("Generator::nextChunk does not allocate", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("cube");
    Generator g(pool, 77);
    (void)g.nextChunk(); // warm-up, in case the first call sizes anything

    const std::size_t before = g_allocations;
    const ChunkPrefab* last = nullptr;
    for (int i = 0; i < 10000; ++i) {
        last = g.nextChunk().prefab;
    }
    CHECK(g_allocations == before);
    CHECK(last != nullptr);
}
