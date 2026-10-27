// M2.5: game::ChunkLibrary (owns the prefabs) and game::Generator (seeded, rule-filtered picks).
// Pure logic on hand-built chunks, plus the real assets/chunks/ directory for the library.

#include "game/chunk.hpp"
#include "game/generator.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using game::ChunkData;
using game::ChunkLibrary;
using game::Generator;
using game::GeneratorRules;

// ------------------------------------------------------------------ allocation counter
// NOLINTBEGIN(readability-inconsistent-declaration-parameter-name)
// NOLINTBEGIN(cppcoreguidelines-no-malloc)
// NOLINTBEGIN(cppcoreguidelines-owning-memory)
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(misc-use-anonymous-namespace)
// NOLINTBEGIN(readability-redundant-declaration)
std::size_t g_allocations = 0;

void* operator new(std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    return operator new(size);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
// NOLINTEND(readability-redundant-declaration)
// NOLINTEND(misc-use-anonymous-namespace)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTEND(cppcoreguidelines-owning-memory)
// NOLINTEND(cppcoreguidelines-no-malloc)
// NOLINTEND(readability-inconsistent-declaration-parameter-name)

namespace {

ChunkData chunk(std::string name, std::vector<std::string> tags) {
    ChunkData c;
    c.name = std::move(name);
    c.tags = std::move(tags);
    c.placements.push_back(
        game::Placement{.assetName = "box", .position = {}, .rotY = 0.0F, .scale = 1.0F});
    return c;
}

// The M2 cube set: one start chunk, one plain filler, one feature.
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
        out.push_back(g.nextChunk().name);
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

    const std::vector<const ChunkData*> cube = lib.withTag("cube");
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
    CHECK(lib.chunks().size() == 11);

    // Sorted by file name, so a seed means the same sequence on every machine.
    std::vector<std::string> names;
    for (const ChunkData& c : lib.chunks()) {
        names.push_back(c.name);
    }
    CHECK(std::ranges::is_sorted(names));

    CHECK(lib.withTag("cube").size() == 3);
    CHECK(lib.withTag("start").size() == 2); // cube_empty and entrance
    CHECK(lib.withTag("feature").size() == 2);
    REQUIRE(lib.find("stairs") != nullptr);
    CHECK(lib.find("stairs")->exitY == 1.0F);

    SECTION("a missing directory fails instead of throwing") {
        ChunkLibrary empty;
        CHECK_FALSE(empty.loadDirectory(dir / "does_not_exist"));
        CHECK(empty.chunks().empty());
    }
    SECTION("a directory without chunks fails") {
        ChunkLibrary empty;
        CHECK_FALSE(empty.loadDirectory(fs::path(platform::fs::assetRoot()) / "shaders"));
    }
}

// ------------------------------------------------------------------ determinism
TEST_CASE("The same seed gives the same sequence; a different seed does not", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkData*> pool = lib.withTag("cube");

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
        // non-start pick for seed 5489 must be the same everywhere.
        Generator g(pool, 5489, GeneratorRules{.startChunks = 0});
        const std::string first = g.nextChunk().name;
        // mt19937's first output for 5489 is 3499211612; 3499211612 % 3 == 2 -> cube_wall
        CHECK(first == "cube_wall");
    }
}

// ------------------------------------------------------------------ rules
TEST_CASE("The first chunks after every reset are start chunks", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkData*> pool = lib.withTag("cube");

    for (const std::uint32_t seed : {1U, 2U, 3U, 12345U, 0xFFFFFFFFU}) {
        Generator g(pool, seed);
        INFO("seed " << seed);
        CHECK(g.nextChunk().hasTag("start"));
        CHECK(g.nextChunk().hasTag("start"));
        (void)sequence(g, 50);
        g.reset(seed + 1);
        CHECK(g.nextChunk().hasTag("start"));
        CHECK(g.nextChunk().hasTag("start"));
    }

    SECTION("startChunks is configurable, including zero") {
        Generator g(pool, 99, GeneratorRules{.startChunks = 4});
        for (int i = 0; i < 4; ++i) {
            CHECK(g.nextChunk().hasTag("start"));
        }
        std::set<std::string> seen;
        Generator h(pool, 99, GeneratorRules{.startChunks = 0});
        for (int i = 0; i < 100; ++i) {
            seen.insert(h.nextChunk().name);
        }
        CHECK(seen.size() == 3); // no forced start phase: everything shows up early
    }
}

TEST_CASE("Never two feature chunks in a row, and everything else gets used", "[game][generator]") {
    ChunkLibrary lib = cubeLibrary();
    lib.add(chunk("cube_pit", {"cube", "feature"})); // two features make the rule meaningful
    const std::vector<const ChunkData*> pool = lib.withTag("cube");

    Generator g(pool, 2024);
    std::map<std::string, int> counts;
    bool previousFeature = false;
    int violations = 0;
    for (int i = 0; i < 10000; ++i) {
        const ChunkData& c = g.nextChunk();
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
    SECTION("no start chunk in the pool: the start phase still produces chunks") {
        ChunkLibrary lib;
        lib.add(chunk("a", {"filler"}));
        lib.add(chunk("b", {"feature"}));
        const std::vector<const ChunkData*> pool = lib.withTag("filler");
        Generator g(pool, 1);
        CHECK(g.nextChunk().name == "a");
        CHECK(g.nextChunk().name == "a");
    }
    SECTION("only feature chunks: adjacency cannot be avoided, so it is allowed") {
        ChunkLibrary lib;
        lib.add(chunk("f1", {"feature"}));
        lib.add(chunk("f2", {"feature"}));
        const std::vector<const ChunkData*> pool = lib.withTag("feature");
        Generator g(pool, 1, GeneratorRules{.startChunks = 0});
        for (int i = 0; i < 20; ++i) {
            CHECK(g.nextChunk().hasTag("feature"));
        }
    }
    SECTION("a single-chunk pool just repeats it") {
        ChunkLibrary lib;
        lib.add(chunk("only", {"cube"}));
        const std::vector<const ChunkData*> pool = lib.withTag("cube");
        Generator g(pool, 1);
        CHECK(sequence(g, 5) == std::vector<std::string>(5, "only"));
    }
}

// ------------------------------------------------------------------ no allocation
TEST_CASE("Generator::nextChunk does not allocate", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkData*> pool = lib.withTag("cube");
    Generator g(pool, 77);
    (void)g.nextChunk(); // warm-up, in case the first call sizes anything

    const std::size_t before = g_allocations;
    const ChunkData* last = nullptr;
    for (int i = 0; i < 10000; ++i) {
        last = &g.nextChunk();
    }
    CHECK(g_allocations == before);
    CHECK(last != nullptr);
}

// ------------------------------------------------------------------ M2.9: easy share
TEST_CASE("Easy share 0 spends no draw: sequences are unchanged", "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkData*> pool = lib.withTag("cube");
    Generator plain(pool, 2024);
    CHECK(plain.easyShare() == 0.0F); // the default: the M2.5 behaviour
    Generator zero(pool, 2024);
    zero.setEasyShare(0.0F);
    CHECK(sequence(plain, 500) == sequence(zero, 500));

    SECTION("the share is clamped to [0, 1]") {
        zero.setEasyShare(-1.0F);
        CHECK(zero.easyShare() == 0.0F);
        zero.setEasyShare(7.0F);
        CHECK(zero.easyShare() == 1.0F);
    }
}

TEST_CASE("Easy share forces start chunks with the given probability after the start phase",
          "[game][generator]") {
    const ChunkLibrary lib = cubeLibrary();
    const std::vector<const ChunkData*> pool = lib.withTag("cube");

    SECTION("share 1: only start chunks, for ever") {
        Generator g(pool, 5);
        g.setEasyShare(1.0F);
        for (int i = 0; i < 200; ++i) {
            CHECK(g.nextChunk().hasTag("start"));
        }
    }
    SECTION("share 0.5: about half of the picks after the start phase are start chunks") {
        Generator g(pool, 99, GeneratorRules{.startChunks = 0});
        g.setEasyShare(0.5F);
        int easy = 0;
        for (int i = 0; i < 10000; ++i) {
            easy += g.nextChunk().hasTag("start") ? 1 : 0;
        }
        // Forced picks are start chunks; the other half picks uniformly among all three cube
        // chunks, one of which is the start chunk: expected 0.5 + 0.5 / 3 = 0.667.
        CHECK(easy > 6300);
        CHECK(easy < 7000);
    }
    SECTION("the share can change between picks, as the game lowers it with distance") {
        Generator g(pool, 7, GeneratorRules{.startChunks = 0});
        int easyLate = 0;
        for (int i = 0; i < 2000; ++i) {
            g.setEasyShare(i < 1000 ? 1.0F : 0.0F);
            const bool start = g.nextChunk().hasTag("start");
            if (i < 1000) {
                CHECK(start);
            } else {
                easyLate += start ? 1 : 0;
            }
        }
        CHECK(easyLate < 500); // ~1/3 by chance, never forced
    }
    SECTION("the same seed and share schedule replay identically") {
        const auto run = [&] {
            Generator g(pool, 31415);
            std::vector<std::string> names;
            for (int i = 0; i < 300; ++i) {
                g.setEasyShare(0.5F - (static_cast<float>(i) / 600.0F));
                names.push_back(g.nextChunk().name);
            }
            return names;
        };
        CHECK(run() == run());
    }
    SECTION("no start chunk in the pool: the share is ignored") {
        ChunkLibrary noStart;
        noStart.add(chunk("a", {"filler"}));
        noStart.add(chunk("b", {"feature"}));
        const std::vector<const ChunkData*> p2 = noStart.withTag("filler");
        Generator g(p2, 1, GeneratorRules{.startChunks = 0});
        g.setEasyShare(1.0F);
        CHECK(g.nextChunk().name == "a");
    }
    SECTION("still no allocation") {
        Generator g(pool, 77);
        g.setEasyShare(0.5F);
        (void)g.nextChunk();
        const std::size_t before = g_allocations;
        for (int i = 0; i < 10000; ++i) {
            (void)g.nextChunk();
        }
        CHECK(g_allocations == before);
    }
}
