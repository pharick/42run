// M2.5: game::ChunkLibrary (owns the prefabs) and game::Generator (seeded, rule-filtered picks).
// Pure logic on hand-built chunks, plus the real assets/chunks/ directory for the library.
// Two rules: the first flatStart picks are flat chunks (exitY == 0) tagged `start`, so a run
// begins on level floor under open sky (M4.10: a room's light is its prefab's daylightFactor,
// and only a start chunk promises daylight), and a feature chunk never follows another. A pick
// is the prefab and nothing else: the M3.7b light level per pick is gone, and with it the
// second draw, so one pick is one draw of the seeded stream.

#include "game/world/chunk.hpp"
#include "game/world/generator.hpp"
#include "game/world/tags.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/capture_stderr.hpp"
#include "support/fixtures.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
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

// The library of the .chunk files in `dir`. The type is move-only, so there is no value_or, and
// clang-tidy does not take a REQUIRE for a check of the optional: hence the second test.
ChunkLibrary loaded(const fs::path& dir) {
    std::optional<ChunkLibrary> library = ChunkLibrary::loadDirectory(dir);
    REQUIRE(library.has_value());
    if (!library) {
        std::abort();
    }
    return std::move(*library);
}

std::vector<std::string> sequence(Generator& g, int n) {
    std::vector<std::string> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back(g.nextChunk()->name);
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
    const ChunkLibrary lib = loaded(dir);
    CHECK(lib.chunks().size() == 12);

    // Sorted by file name, so a seed means the same sequence on every machine.
    std::vector<std::string> names;
    for (const ChunkPrefab& c : lib.chunks()) {
        names.push_back(c.name);
    }
    CHECK(std::ranges::is_sorted(names));

    CHECK(lib.withTag("cube").empty());          // the fixtures live under tests/
    CHECK(lib.withTag("kit").size() == 12);      // every chunk the game ships
    CHECK(lib.withTag("start").size() == 1);     // entrance: a run opens under open sky
    CHECK(lib.withTag("feature").size() == 1);   // thai_area
    CHECK(lib.withTag("elevation").size() == 2); // stairs and stairs_down
    REQUIRE(lib.find("stairs") != nullptr);
    CHECK(lib.find("stairs")->exitY == 1.0F);
    REQUIRE(lib.find("stairs_down") != nullptr);
    CHECK(lib.find("stairs_down")->exitY == -1.0F);

    SECTION("a missing directory gives no library instead of throwing") {
        const CaptureStderr capture;
        CHECK_FALSE(ChunkLibrary::loadDirectory(dir / "does_not_exist").has_value());
        CHECK(capture.str().find("does_not_exist: failed to read directory (") !=
              std::string::npos);
    }
    SECTION("a directory without chunks fails") {
        const CaptureStderr capture;
        CHECK_FALSE(ChunkLibrary::loadDirectory(fs::path(platform::fs::assetRoot()) / "shaders")
                        .has_value());
        CHECK(capture.str().ends_with("shaders: no .chunk files found\n"));
    }
    SECTION("the fixtures directory loads the same way: three cube chunks, none tagged kit") {
        const ChunkLibrary cubes = loaded(fixtures::root() / "chunks");
        CHECK(cubes.chunks().size() == 3);
        CHECK(cubes.withTag("cube").size() == 3);
        CHECK(cubes.withTag("kit").empty());
        CHECK(cubes.withTag("start").size() == 1);   // cube_empty
        CHECK(cubes.withTag("feature").size() == 1); // cube_wall
    }
}

// ------------------------------------------------------------------ determinism
// M4.19f: loadDirectory is a static factory. It returns a whole library or none, as Kit::load
// does, where the two-phase `ChunkLibrary lib; lib.loadDirectory(dir)` could leave a library
// holding the files before the bad one.
TEST_CASE("ChunkLibrary::loadDirectory gives a whole library or none", "[game][generator]") {
    const TempDir tmp;
    const std::string good = "tag t\nplace box 0 0 -1 0 1\n";

    SECTION("one bad file among good ones gives no library, and names the file") {
        (void)tmp.write("a_good.chunk", good);
        (void)tmp.write("b_bad.chunk", "tag t\nplace box 0 0\n");
        (void)tmp.write("c_good.chunk", good);
        const CaptureStderr capture;
        CHECK_FALSE(ChunkLibrary::loadDirectory(tmp.path()).has_value());
        CHECK(capture.str().find("b_bad.chunk:2: ") != std::string::npos);
        CHECK(std::ranges::count(capture.str(), '\n') == 1); // printed once, by loadChunk
    }
    SECTION("only .chunk files count, in name order") {
        (void)tmp.write("b.chunk", good);
        (void)tmp.write("a.chunk", good);
        (void)tmp.write("notes.txt", "not a chunk");
        const ChunkLibrary library = loaded(tmp.path());
        REQUIRE(library.chunks().size() == 2);
        CHECK(library.chunks()[0].name == "a");
        CHECK(library.chunks()[1].name == "b");
    }
}

TEST_CASE("ChunkLibrary is move-only, and a move keeps every prefab where the pointers point",
          "[game][generator]") {
    // The pool Game hands the Generator, and the Track's slots, hold `const ChunkPrefab*` into
    // the library. Game::create loads it and then moves it into the Game: the prefabs must not
    // move. A copy would leave every pointer in the library it was copied from, so there is none.
    STATIC_CHECK_FALSE(std::is_copy_constructible_v<ChunkLibrary>);
    STATIC_CHECK_FALSE(std::is_copy_assignable_v<ChunkLibrary>);
    STATIC_CHECK(std::is_nothrow_move_constructible_v<ChunkLibrary>);
    STATIC_CHECK(std::is_nothrow_move_assignable_v<ChunkLibrary>);
    STATIC_CHECK(std::is_default_constructible_v<ChunkLibrary>); // empty: add() fills it

    SECTION("move construction, as Game::create does it") {
        ChunkLibrary source = cubeLibrary();
        const std::vector<const ChunkPrefab*> pool = source.withTag("cube");
        REQUIRE(pool.size() == 3);
        const ChunkLibrary library(std::move(source));
        CHECK(library.withTag("cube") == pool);
        CHECK(library.find("cube_wall") == pool[2]);
        CHECK(pool[0]->name == "cube_empty"); // and the prefab is still whole
    }
    SECTION("move assignment") {
        ChunkLibrary source = cubeLibrary();
        const std::vector<const ChunkPrefab*> pool = source.withTag("cube");
        ChunkLibrary library;
        CHECK(library.chunks().empty());
        library = std::move(source);
        CHECK(library.withTag("cube") == pool);
    }
}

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
        // No start phase, or only cube_empty (the one start chunk) could open the run.
        Generator g(pool, 5489, GeneratorTuning{.flatStart = 0});
        const std::string first = g.nextChunk()->name;
        // mt19937's first output for 5489 is 3499211612; 3499211612 % 3 == 2 -> cube_wall
        CHECK(first == "cube_wall");
    }
}

// ------------------------------------------------------------------ rules
namespace {

// Two flat start chunks, a flat room and both staircases: what the start rule tells apart.
ChunkLibrary stairsLibrary() {
    ChunkLibrary lib;
    lib.add(chunk("flat_a", {"kit", "start"}));
    lib.add(chunk("flat_b", {"kit", "start"}));
    lib.add(chunk("room", {"kit"})); // flat, but not a place to open a run
    ChunkPrefab up = chunk("up", {"kit"});
    up.exitY = 1.0F;
    lib.add(std::move(up));
    ChunkPrefab down = chunk("down", {"kit"});
    down.exitY = -1.0F;
    lib.add(std::move(down));
    return lib;
}

} // namespace

TEST_CASE("The first flatStart picks after every reset are flat start chunks",
          "[game][generator]") {
    const ChunkLibrary lib = stairsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");
    STATIC_CHECK(GeneratorTuning{}.flatStart == 3);
    STATIC_CHECK(game::kKitTag == "kit");
    STATIC_CHECK(game::kFeatureTag == "feature");
    STATIC_CHECK(game::kStartTag == "start");
    STATIC_CHECK(game::kOutdoorTag == "outdoor");

    // The slot behind the start line, the one under the player and the one ahead: with all
    // three flat the spawn floor is 0 and the first 24 m have no ramp.
    std::set<std::string> first;
    for (std::uint32_t seed = 1; seed <= 60; ++seed) {
        Generator g(pool, seed);
        INFO("seed " << seed);
        for (int round = 0; round < 2; ++round) {
            for (int i = 0; i < 3; ++i) {
                const ChunkPrefab& c = *g.nextChunk();
                first.insert(c.name);
                CHECK(c.exitY == 0.0F);
                CHECK(c.hasTag("start"));
            }
            (void)sequence(g, 50);
            g.reset(seed + 1);
        }
    }
    // Both start chunks open runs; the flat room without the tag and the staircases never do.
    CHECK(first == std::set<std::string>{"flat_a", "flat_b"});

    SECTION("after the phase the staircases come up like everything else") {
        Generator g(pool, 2024);
        (void)sequence(g, 3);
        std::map<std::string, int> counts;
        for (int i = 0; i < 4000; ++i) {
            ++counts[g.nextChunk()->name];
        }
        CHECK(counts.size() == 5);
        for (const auto& [name, n] : counts) {
            INFO(name);
            CHECK(n > 600); // uniform over the five
        }
    }
    SECTION("flatStart is configurable, including zero") {
        Generator five(pool, 99, GeneratorTuning{.flatStart = 5});
        for (int i = 0; i < 5; ++i) {
            CHECK(five.nextChunk()->exitY == 0.0F);
        }
        bool stairsFirst = false;
        for (std::uint32_t seed = 1; seed <= 60 && !stairsFirst; ++seed) {
            Generator none(pool, seed, GeneratorTuning{.flatStart = 0});
            stairsFirst = none.nextChunk()->exitY != 0.0F;
        }
        CHECK(stairsFirst); // no phase: a staircase may open the run
    }
    SECTION("a start chunk that is not flat does not open a run either") {
        ChunkLibrary sloped;
        sloped.add(chunk("flat_start", {"kit", "start"}));
        ChunkPrefab ramp = chunk("ramp_start", {"kit", "start"});
        ramp.exitY = 1.0F;
        sloped.add(std::move(ramp));
        sloped.add(chunk("room", {"kit"}));
        const std::vector<const ChunkPrefab*> slopedPool = sloped.withTag("kit");
        for (std::uint32_t seed = 1; seed <= 60; ++seed) {
            Generator g(slopedPool, seed);
            INFO("seed " << seed);
            CHECK(sequence(g, 3) == std::vector<std::string>(3, "flat_start"));
        }
    }
    SECTION("a pool with no flat start chunk opens with anything it has") {
        // The rule cannot be met, so the whole pool is the fallback: staircases included. The
        // shipped pool has `entrance`; this pins what a pool without one does.
        ChunkLibrary untagged;
        untagged.add(chunk("room", {"kit"}));
        ChunkPrefab up = chunk("up", {"kit"});
        up.exitY = 1.0F;
        untagged.add(std::move(up));
        const std::vector<const ChunkPrefab*> untaggedPool = untagged.withTag("kit");
        std::set<std::string> openers;
        for (std::uint32_t seed = 1; seed <= 60; ++seed) {
            Generator g(untaggedPool, seed);
            openers.insert(g.nextChunk()->name);
        }
        CHECK(openers == std::set<std::string>{"room", "up"});
    }
    SECTION("the flat phase and the feature rule hold together") {
        ChunkLibrary mixed;
        mixed.add(chunk("flat_feature", {"kit", "feature", "start"}));
        mixed.add(chunk("flat_plain", {"kit", "start"}));
        ChunkPrefab ramp = chunk("ramp_feature", {"kit", "feature"});
        ramp.exitY = 1.0F;
        mixed.add(std::move(ramp));
        const std::vector<const ChunkPrefab*> mixedPool = mixed.withTag("kit");
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            Generator g(mixedPool, seed);
            bool previousFeature = false;
            for (int i = 0; i < 30; ++i) {
                const ChunkPrefab& c = *g.nextChunk();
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
        const ChunkPrefab& c = *g.nextChunk();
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
            CHECK(g.nextChunk()->hasTag("feature"));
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
            seen.insert(g.nextChunk()->name);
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

// ------------------------------------------------------------------ M4.10: a pick is a prefab
namespace {

// A yard (outdoor, open sky) and two rooms.
ChunkLibrary roomsLibrary() {
    ChunkLibrary lib;
    lib.add(chunk("yard", {"kit", "outdoor"}));
    lib.add(chunk("room_a", {"kit"}));
    lib.add(chunk("room_b", {"kit"}));
    return lib;
}

} // namespace

TEST_CASE("A pick is one draw: no tag and no daylight factor moves the stream",
          "[game][generator]") {
    const ChunkLibrary lib = roomsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");

    SECTION("every pick is a prefab of the pool, never null") {
        Generator g(pool, 3);
        for (int i = 0; i < 300; ++i) {
            const ChunkPrefab* pick = g.nextChunk();
            REQUIRE(pick != nullptr);
            CHECK(std::ranges::find(pool, pick) != pool.end());
        }
    }
    SECTION("the outdoor tag and the daylight factor do not change what a seed lays") {
        // The same three names, in the same order, with no outdoor tag and other factors: if
        // either fed the generator, the sequences would part.
        ChunkLibrary plain;
        ChunkPrefab yard = chunk("yard", {"kit"});
        yard.daylightFactor = 0.0F;
        plain.add(std::move(yard));
        ChunkPrefab roomA = chunk("room_a", {"kit"});
        roomA.daylightFactor = 1.0F;
        plain.add(std::move(roomA));
        plain.add(chunk("room_b", {"kit"}));
        const std::vector<const ChunkPrefab*> plainPool = plain.withTag("kit");
        for (std::uint32_t seed = 1; seed <= 20; ++seed) {
            Generator a(pool, seed);
            Generator b(plainPool, seed);
            INFO("seed " << seed);
            CHECK(sequence(a, 200) == sequence(b, 200));
        }
    }
    SECTION("mt19937's first three outputs for seed 5489 pick the first three chunks") {
        // 3499211612, 581869302, 3890346734: each % 3 is the index, so one pick is one draw.
        // A second draw per pick, as the M3.7b light level took, would give indices 2, 2, ...
        Generator g(pool, 5489, GeneratorTuning{.flatStart = 0});
        CHECK(sequence(g, 3) == std::vector<std::string>{"room_b", "yard", "room_b"});
    }
}

// ------------------------------------------------------------------ tuning
TEST_CASE("Generator::setTuning: the next picks follow the new rules, the history stays",
          "[game][generator]") {
    const ChunkLibrary lib = roomsLibrary();
    const std::vector<const ChunkPrefab*> pool = lib.withTag("kit");

    SECTION("the chunk sequence is the same as with the rules from the start") {
        Generator fromStart(pool, 11, GeneratorTuning{.flatStart = 0});
        Generator switched(pool, 11);
        switched.setTuning(GeneratorTuning{.flatStart = 0});
        CHECK(sequence(fromStart, 40) == sequence(switched, 40));
    }
    SECTION("a reset keeps the tuning") {
        const ChunkLibrary stairs = stairsLibrary();
        const std::vector<const ChunkPrefab*> stairPool = stairs.withTag("kit");
        Generator g(stairPool, 7);
        g.setTuning(GeneratorTuning{.flatStart = 8});
        g.reset(8);
        for (int i = 0; i < 8; ++i) {
            CHECK(g.nextChunk()->hasTag("start"));
        }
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
            CHECK(g.nextChunk()->exitY == 0.0F);
            CHECK(g.nextChunk()->exitY == 0.0F);
            CHECK(g.nextChunk()->exitY == 0.0F);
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
        last = g.nextChunk();
    }
    CHECK(g_allocations == before);
    CHECK(last != nullptr);
}
