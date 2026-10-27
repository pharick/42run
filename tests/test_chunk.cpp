// M2.4: the .chunk text format (tools/json2chunk.py writes it, game::parseChunk reads it).
// Inline fixtures for the grammar and the error paths; the real files under assets/chunks/
// for the integration side (needs the assets/ copy next to the binaries).

#include "game/chunk.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstddef>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using game::ChunkParseResult;
using game::ChunkPrefab;
using game::Placement;

namespace {

constexpr std::string_view kFixture = "# a hand-written fixture\n"
                                      "tag feature\n"
                                      "tag thai\n"
                                      "exitY 1\n"
                                      "ceilingY 4.5\n"
                                      "\n"
                                      "place floor_tile_a -5 0 -1 0 1\n"
                                      "place desk 0 0 -6.5 90 1\n"
                                      "place coin 2 1.2 -11 0 0.8\n";

// Parses and requires success; `where` names the call site in the failure message.
ChunkPrefab parsed(std::string_view text, std::string_view name = "fixture.chunk") {
    const ChunkParseResult r = game::parseChunk(text, name);
    INFO(r.error);
    REQUIRE(r.prefab.has_value());
    return r.prefab.value_or(ChunkPrefab{});
}

// Parses and requires failure; returns the error text.
std::string rejected(std::string_view text, std::string_view name = "bad.chunk") {
    const ChunkParseResult r = game::parseChunk(text, name);
    CHECK_FALSE(r.prefab.has_value());
    CHECK_FALSE(r.error.empty());
    return r.error;
}

bool startsWith(std::string_view s, std::string_view prefix) {
    return s.starts_with(prefix);
}

} // namespace

// ------------------------------------------------------------------ grammar
TEST_CASE("parseChunk reads tags, headers and placements", "[game][chunk]") {
    const ChunkPrefab c = parsed(kFixture);

    CHECK(c.name == "fixture.chunk");
    CHECK(c.tags == std::vector<std::string>{"feature", "thai"});
    CHECK(c.hasTag("feature"));
    CHECK(c.hasTag("thai"));
    CHECK_FALSE(c.hasTag("filler"));
    CHECK_FALSE(c.hasTag("fea")); // whole-word match only
    CHECK(c.exitY == 1.0F);
    CHECK(c.ceilingY == 4.5F);

    REQUIRE(c.placements.size() == 3);
    const Placement& desk = c.placements[1];
    CHECK(desk.assetName == "desk");
    CHECK(desk.position == math::Vec3(0.0F, 0.0F, -6.5F));
    CHECK(desk.rotY == 90.0F);
    CHECK(desk.scale == 1.0F);
    const Placement& coin = c.placements[2];
    CHECK(coin.assetName == "coin");
    CHECK(coin.position.y == 1.2F);
    CHECK(coin.scale == 0.8F);
    STATIC_CHECK(ChunkPrefab::kLength == 12.0F);
}

TEST_CASE("parseChunk defaults, whitespace and line endings", "[game][chunk]") {
    SECTION("exitY and ceilingY are optional") {
        const ChunkPrefab c = parsed("tag filler\nplace box 0 0 -1 0 1\n");
        CHECK(c.exitY == 0.0F);
        CHECK(c.ceilingY == 3.0F);
    }
    SECTION("CRLF endings, tabs, leading spaces and a missing final newline") {
        const ChunkPrefab c =
            parsed("tag filler\r\n  place\tbox\t2\t0\t-3\t0\t1\r\n\r\nplace box -2 0 -5 0 1");
        REQUIRE(c.placements.size() == 2);
        CHECK(c.placements[0].position == math::Vec3(2.0F, 0.0F, -3.0F));
        CHECK(c.placements[1].position == math::Vec3(-2.0F, 0.0F, -5.0F));
    }
    SECTION("full-line comments and blank lines are skipped but still counted") {
        // The bad line is line 5 only if comments and blanks count.
        const std::string err = rejected("# one\n\n# three\ntag filler\nplace box 0 0 -1 0\n");
        CHECK(startsWith(err, "bad.chunk:5:"));
    }
    SECTION("chunk-local z spans the whole chunk, both edges inclusive") {
        const ChunkPrefab c = parsed("tag t\nplace box 0 0 0 0 1\nplace box 0 0 -12 0 1\n");
        CHECK(c.placements.size() == 2);
    }
}

// ------------------------------------------------------------------ errors: name:line: message
TEST_CASE("parseChunk rejects a bad line with name:line", "[game][chunk]") {
    SECTION("unknown keyword") {
        const std::string err = rejected("tag filler\nplcae box 0 0 -1 0 1\n");
        INFO(err);
        CHECK(startsWith(err, "bad.chunk:2:"));
        CHECK(err.find("plcae") != std::string::npos); // the offending token is named
    }
    SECTION("place with too few fields") {
        CHECK(startsWith(rejected("tag filler\nplace box 0 0 -1 0\n"), "bad.chunk:2:"));
    }
    SECTION("place with too many fields") {
        CHECK(startsWith(rejected("tag filler\nplace box 0 0 -1 0 1 extra\n"), "bad.chunk:2:"));
    }
    SECTION("a number that is not a number") {
        CHECK(startsWith(rejected("tag filler\nplace box 0 0 -1 ninety 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag filler\nplace box 0 0 -1 0 1.5x\n"), "bad.chunk:2:"));
        CHECK(
            startsWith(rejected("tag filler\nexitY one\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
    }
    SECTION("tag without a word, or with two") {
        CHECK(startsWith(rejected("tag\nplace box 0 0 -1 0 1\n"), "bad.chunk:1:"));
        CHECK(startsWith(rejected("tag a b\nplace box 0 0 -1 0 1\n"), "bad.chunk:1:"));
    }
    SECTION("headers take exactly one value") {
        CHECK(startsWith(rejected("tag t\nexitY 1 2\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nceilingY\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
    }
    SECTION("z outside the chunk") {
        CHECK(startsWith(rejected("tag t\nplace box 0 0 1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nplace box 0 0 -12.5 0 1\n"), "bad.chunk:2:"));
    }
    SECTION("non-positive scale") {
        CHECK(startsWith(rejected("tag t\nplace box 0 0 -1 0 0\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nplace box 0 0 -1 0 -1\n"), "bad.chunk:2:"));
    }
    SECTION("a chunk needs at least one tag and one placement") {
        CHECK(startsWith(rejected("place box 0 0 -1 0 1\n"), "bad.chunk:"));
        CHECK(startsWith(rejected("tag filler\n"), "bad.chunk:"));
        CHECK(startsWith(rejected(""), "bad.chunk:"));
        CHECK(startsWith(rejected("# only a comment\n"), "bad.chunk:"));
    }
    SECTION("the first error wins and nothing after it is parsed") {
        const std::string err = rejected("tag t\nplace box 0 0 -1 0 x\nplace box 0 0 -1 0 y\n");
        CHECK(startsWith(err, "bad.chunk:2:"));
    }
}

// ------------------------------------------------------------------ the files on disk
TEST_CASE("loadChunk reads every chunk under assets/chunks", "[game][chunk][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const fs::path dir = root / "chunks";
    REQUIRE(fs::is_directory(dir));

    // Every asset a chunk refers to must exist as a kit mesh.
    std::set<std::string> kit;
    for (const fs::directory_entry& e : fs::directory_iterator(root / "models")) {
        if (e.path().extension() == ".obj") {
            kit.insert(e.path().stem().string());
        }
    }
    REQUIRE(kit.contains("desk"));

    std::set<std::string> names;
    std::size_t placements = 0;
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        if (e.path().extension() != ".chunk") {
            continue;
        }
        const ChunkParseResult r = game::loadChunk(e.path());
        INFO(e.path().filename().string() << ": " << r.error);
        REQUIRE(r.prefab.has_value());
        const ChunkPrefab c = r.prefab.value_or(ChunkPrefab{});
        names.insert(e.path().stem().string());
        CHECK_FALSE(c.tags.empty());
        CHECK_FALSE(c.placements.empty());
        for (const Placement& p : c.placements) {
            INFO(c.name << ": " << p.assetName);
            CHECK(kit.contains(p.assetName));
            CHECK(p.position.z <= 0.0F);
            CHECK(p.position.z >= -ChunkPrefab::kLength);
            CHECK(p.scale > 0.0F);
        }
        placements += c.placements.size();
    }

    // The eight prefabs from chunks.json plus the three M2 cube chunks.
    CHECK(names == std::set<std::string>{"cube_empty", "cube_slalom", "cube_wall", "desk_area",
                                         "entrance", "narrow_corridor", "open_space", "sky_walk",
                                         "stairs", "straight", "thai_area"});
    CHECK(placements == 916); // tools/json2chunk.py prints this total

    SECTION("a few known facts from chunks.json survive the conversion") {
        const ChunkPrefab stairs =
            game::loadChunk(dir / "stairs.chunk").prefab.value_or(ChunkPrefab{});
        CHECK(stairs.hasTag("elevation"));
        CHECK(stairs.exitY == 1.0F);
        CHECK(stairs.ceilingY == 4.0F);
        CHECK(stairs.placements.size() == 104);

        const ChunkPrefab sky =
            game::loadChunk(dir / "sky_walk.chunk").prefab.value_or(ChunkPrefab{});
        CHECK(sky.hasTag("bridge"));
        CHECK(sky.hasTag("outdoor"));
        CHECK(sky.exitY == 0.0F);

        const ChunkPrefab straight =
            game::loadChunk(dir / "straight.chunk").prefab.value_or(ChunkPrefab{});
        CHECK(straight.placements.size() == 121);
    }
    SECTION("the cube chunks: a 6 x 6 floor plus cubes") {
        const ChunkPrefab empty =
            game::loadChunk(dir / "cube_empty.chunk").prefab.value_or(ChunkPrefab{});
        CHECK(empty.hasTag("start"));
        CHECK(empty.placements.size() == 36);
        for (const Placement& p : empty.placements) {
            CHECK(startsWith(p.assetName, "floor_tile_"));
        }

        const ChunkPrefab wall =
            game::loadChunk(dir / "cube_wall.chunk").prefab.value_or(ChunkPrefab{});
        CHECK(wall.hasTag("feature"));
        int cubes = 0;
        for (const Placement& p : wall.placements) {
            cubes += p.assetName == "box" ? 1 : 0;
        }
        CHECK(cubes == 4);
    }
}

TEST_CASE("loadChunk reports a missing file by path", "[game][chunk][assets]") {
    const fs::path missing = fs::path(platform::fs::assetRoot()) / "chunks" / "nope.chunk";
    const ChunkParseResult r = game::loadChunk(missing);
    CHECK_FALSE(r.prefab.has_value());
    CHECK(r.error.find("nope.chunk") != std::string::npos);
}
