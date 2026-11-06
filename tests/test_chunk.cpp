// M2.4: the .chunk text format (tools/json2chunk.py writes it, game::parseChunk reads it). A
// rejected chunk prints one compiler-style line and returns nullopt, like the other parsers.
// Inline fixtures for the grammar and the error paths; the real files under assets/chunks/
// for the integration side (needs the assets/ copy next to the binaries).

#include "game/chunk.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using game::ChunkPrefab;
using game::Placement;

namespace {

constexpr std::string_view kFixture = "# a hand-written fixture\n"
                                      "tag feature\n"
                                      "tag thai\n"
                                      "exitY 1\n"
                                      "ramp -4 2\n"
                                      "ceilingY 4.5\n"
                                      "\n"
                                      "place floor_tile_a -5 0 -1 0 1\n"
                                      "place desk 0 0 -6.5 90 1\n"
                                      "place coin 2 1.2 -11 0 0.8\n";

class CaptureStderr {
public:
    CaptureStderr() : old_{std::cerr.rdbuf(buffer_.rdbuf())} {}
    ~CaptureStderr() { std::cerr.rdbuf(old_); }
    CaptureStderr(const CaptureStderr&) = delete;
    CaptureStderr& operator=(const CaptureStderr&) = delete;
    CaptureStderr(CaptureStderr&&) = delete;
    CaptureStderr& operator=(CaptureStderr&&) = delete;
    [[nodiscard]] std::string str() const { return buffer_.str(); }

private:
    std::ostringstream buffer_;
    std::streambuf* old_;
};

// Parses and requires success, silently.
ChunkPrefab parsed(std::string_view text, std::string_view name = "fixture.chunk") {
    const CaptureStderr capture;
    const std::optional<ChunkPrefab> r = game::parseChunk(text, name);
    INFO(capture.str());
    REQUIRE(r.has_value());
    CHECK(capture.str().empty());
    return r.value_or(ChunkPrefab{});
}

// Parses and requires failure; returns the one printed line without its newline.
std::string rejected(std::string_view text, std::string_view name = "bad.chunk") {
    const CaptureStderr capture;
    const std::optional<ChunkPrefab> r = game::parseChunk(text, name);
    CHECK_FALSE(r.has_value());
    std::string err = capture.str();
    CHECK_FALSE(err.empty());
    CHECK(std::ranges::count(err, '\n') == 1); // one line, and nothing printed twice
    if (!err.empty() && err.back() == '\n') {
        err.pop_back();
    }
    CHECK_FALSE(err.ends_with('.')); // no trailing period
    return err;
}

// Loads and requires success, silently.
ChunkPrefab loaded(const fs::path& path) {
    const CaptureStderr capture;
    const std::optional<ChunkPrefab> r = game::loadChunk(path);
    INFO(path.filename().string() << ": " << capture.str());
    REQUIRE(r.has_value());
    CHECK(capture.str().empty());
    return r.value_or(ChunkPrefab{});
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
    CHECK(c.rampZ == -4.0F);
    CHECK(c.rampLength == 2.0F);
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
    SECTION("exitY, ramp and ceilingY are optional") {
        const ChunkPrefab c = parsed("tag filler\nplace box 0 0 -1 0 1\n");
        CHECK(c.exitY == 0.0F);
        CHECK(c.rampLength == 0.0F); // no ramp
        CHECK(c.ceilingY == 3.0F);
    }
    SECTION("ramp may start at either edge as long as it fits") {
        CHECK(parsed("tag t\nramp 0 12\nplace box 0 0 -1 0 1\n").rampLength == 12.0F);
        CHECK(parsed("tag t\nramp -11.5 0.5\nplace box 0 0 -1 0 1\n").rampZ == -11.5F);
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
    SECTION("ramp takes exactly two numbers") {
        CHECK(startsWith(rejected("tag t\nramp -4\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nramp -4 2 1\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nramp -4 two\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
    }
    SECTION("ramp must lie inside the chunk and run toward -z") {
        CHECK(startsWith(rejected("tag t\nramp 1 2\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nramp -13 2\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nramp -4 0\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        CHECK(startsWith(rejected("tag t\nramp -4 -2\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        // z - length past the far edge
        CHECK(startsWith(rejected("tag t\nramp -11 2\nplace box 0 0 -1 0 1\n"), "bad.chunk:2:"));
        // ...but ending exactly on it is fine
        CHECK(parsed("tag t\nramp -10 2\nplace box 0 0 -1 0 1\n").rampLength == 2.0F);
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
// ------------------------------------------------------------------ floor profile
TEST_CASE("ChunkPrefab::floorAt is 0, then linear over the ramp, then exitY", "[game][chunk]") {
    SECTION("the stairs shape: exitY 1 over ramp -4 2") {
        const ChunkPrefab c = parsed("tag t\nexitY 1\nramp -4 2\nplace box 0 0 -1 0 1\n");
        CHECK(c.floorAt(0.0F) == 0.0F);  // entry edge
        CHECK(c.floorAt(-3.9F) == 0.0F); // flat part before the ramp
        CHECK(c.floorAt(-4.0F) == 0.0F); // ramp start
        CHECK_THAT(c.floorAt(-4.5F), Catch::Matchers::WithinAbs(0.25, 1e-6));
        CHECK_THAT(c.floorAt(-5.0F), Catch::Matchers::WithinAbs(0.5, 1e-6));
        CHECK_THAT(c.floorAt(-5.5F), Catch::Matchers::WithinAbs(0.75, 1e-6));
        CHECK(c.floorAt(-6.0F) == 1.0F); // ramp end
        CHECK(c.floorAt(-9.0F) == 1.0F);
        CHECK(c.floorAt(-12.0F) == 1.0F); // far edge
    }
    SECTION("a descent: negative exitY goes down the same way") {
        const ChunkPrefab c = parsed("tag t\nexitY -1\nramp -6 2\nplace box 0 0 -1 0 1\n");
        CHECK(c.floorAt(-6.0F) == 0.0F);
        CHECK_THAT(c.floorAt(-7.0F), Catch::Matchers::WithinAbs(-0.5, 1e-6));
        CHECK(c.floorAt(-8.0F) == -1.0F);
        CHECK(c.floorAt(-12.0F) == -1.0F);
    }
    SECTION("exitY without a ramp is a step at the far edge: the floor inside stays 0") {
        const ChunkPrefab c = parsed("tag t\nexitY 1\nplace box 0 0 -1 0 1\n");
        CHECK(c.floorAt(0.0F) == 0.0F);
        CHECK(c.floorAt(-6.0F) == 0.0F);
        CHECK(c.floorAt(-12.0F) == 0.0F);
    }
    SECTION("a flat chunk is 0 everywhere") {
        const ChunkPrefab c = parsed("tag t\nplace box 0 0 -1 0 1\n");
        for (const float z : {0.0F, -0.5F, -6.0F, -11.99F, -12.0F}) {
            CHECK(c.floorAt(z) == 0.0F);
        }
    }
    SECTION("outside the chunk it clamps rather than extrapolates") {
        const ChunkPrefab c = parsed("tag t\nexitY 1\nramp -4 2\nplace box 0 0 -1 0 1\n");
        CHECK(c.floorAt(1.0F) == 0.0F);
        CHECK(c.floorAt(-13.0F) == 1.0F);
    }
}

// ------------------------------------------------------------------ assets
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
        const ChunkPrefab c = loaded(e.path());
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

    // The eight prefabs from chunks.json, stairs_down derived from stairs, and the three M2 cube
    // chunks.
    CHECK(names == std::set<std::string>{"cube_empty", "cube_slalom", "cube_wall", "desk_area",
                                         "entrance", "narrow_corridor", "open_space", "sky_walk",
                                         "stairs", "stairs_down", "straight", "thai_area"});
    CHECK(placements == 948); // tools/json2chunk.py prints this total (M3.6: obstacles are spawned)

    SECTION("a few known facts from chunks.json survive the conversion") {
        const ChunkPrefab stairs = loaded(dir / "stairs.chunk");
        CHECK(stairs.hasTag("kit"));
        CHECK(stairs.hasTag("elevation"));
        CHECK(stairs.exitY == 1.0F);
        CHECK(stairs.rampZ == -4.0F);
        CHECK(stairs.rampLength == 2.0F);
        CHECK(stairs.ceilingY == 4.0F);
        CHECK(stairs.placements.size() == 100);
        // The six stair meshes sit at z = -4 and span [-6, -4]: exactly the ramp.
        int stairMeshes = 0;
        for (const Placement& p : stairs.placements) {
            if (p.assetName == "stairs") {
                ++stairMeshes;
                CHECK(p.position.z == -4.0F);
                CHECK(p.position.y == 0.0F);
            }
        }
        CHECK(stairMeshes == 6);

        // stairs_down is stairs mirrored front to back: same tags and placement count, the
        // mirrored ramp, the floor one metre lower on exit and the ceiling back at the default.
        const ChunkPrefab down = loaded(dir / "stairs_down.chunk");
        CHECK(down.hasTag("kit"));
        CHECK(down.hasTag("elevation"));
        CHECK(down.exitY == -1.0F);
        CHECK(down.rampZ == -6.0F);
        CHECK(down.rampLength == 2.0F);
        CHECK(down.ceilingY == 3.0F);
        CHECK(down.placements.size() == stairs.placements.size());
        for (const Placement& p : down.placements) {
            if (p.assetName == "stairs") {
                CHECK(p.position.z == -8.0F); // mesh spans [-2, 0] rotated 180: covers [-8, -6]
                CHECK(p.position.y == -1.0F); // stands on the lower floor
                CHECK(p.rotY == 180.0F);
            }
        }
        // Up then down returns to the entry height, and the profiles mirror each other.
        CHECK(stairs.exitY + down.exitY == 0.0F);
        for (const float z : {-1.0F, -4.5F, -5.0F, -7.0F, -11.0F}) {
            // down's floor at the mirrored z is stairs' floor there, one metre lower.
            CHECK_THAT(stairs.floorAt(z) - down.floorAt(-ChunkPrefab::kLength - z),
                       Catch::Matchers::WithinAbs(1.0, 1e-6));
        }

        const ChunkPrefab sky = loaded(dir / "sky_walk.chunk");
        CHECK(sky.hasTag("bridge"));
        CHECK(sky.hasTag("outdoor"));
        CHECK(sky.exitY == 0.0F);

        const ChunkPrefab straight = loaded(dir / "straight.chunk");
        CHECK(straight.placements.size() == 116);
        CHECK(straight.hasTag("start")); // the kit pool's second start chunk
    }
    SECTION("the kit invariant: no kit chunk puts a box collider in a lane (M3.6)") {
        // Obstacles are spawned at run time; a chunk is architecture and props only. Resolve the
        // placements against the kit by hand (no mesh registry needed) and rasterise each kit
        // chunk at a slot: every cell must be Free. The cube fixtures may block lanes.
        game::Kit table;
        REQUIRE(table.load(root / "kit.txt"));
        int kitChunks = 0;
        for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
            if (e.path().extension() != ".chunk") {
                continue;
            }
            ChunkPrefab prefab = loaded(e.path());
            if (!prefab.hasTag("kit")) {
                continue;
            }
            ++kitChunks;
            for (Placement& p : prefab.placements) {
                p.kitAsset = table.find(p.assetName);
            }
            const game::LaneOccupancy occ = game::LaneOccupancy::of(prefab);
            std::string blockedCells;
            for (int lane = -1; lane <= 1; ++lane) {
                for (std::size_t m = 0; m < game::LaneOccupancy::kMeters; ++m) {
                    if (occ.at(lane, m) != game::CellKind::Free) {
                        blockedCells += std::to_string(lane) + ":" + std::to_string(m) + " ";
                    }
                }
            }
            INFO(prefab.name << " blocks " << blockedCells);
            CHECK(occ.allFree());
        }
        CHECK(kitChunks == 9);
    }
    SECTION("every chunk from chunks.json is tagged kit; the cube fixtures are not") {
        for (const std::string& name : names) {
            const ChunkPrefab c = loaded(dir / (name + ".chunk"));
            INFO(name);
            CHECK(c.hasTag("kit") == !startsWith(name, "cube_"));
            // A ramp, when declared, lies inside the chunk and ends before or at the far edge.
            if (c.rampLength > 0.0F) {
                CHECK(c.rampZ <= 0.0F);
                CHECK(c.rampZ - c.rampLength >= -ChunkPrefab::kLength);
                CHECK(c.exitY != 0.0F); // a ramp to nowhere would be a mistake
            }
        }
    }
    SECTION("the cube chunks: a 6 x 6 floor plus cubes") {
        const ChunkPrefab empty = loaded(dir / "cube_empty.chunk");
        CHECK(empty.hasTag("start"));
        CHECK(empty.placements.size() == 36);
        for (const Placement& p : empty.placements) {
            CHECK(startsWith(p.assetName, "floor_tile_"));
        }

        const ChunkPrefab wall = loaded(dir / "cube_wall.chunk");
        CHECK(wall.hasTag("feature"));
        int cubes = 0;
        for (const Placement& p : wall.placements) {
            cubes += p.assetName == "box" ? 1 : 0;
        }
        CHECK(cubes == 4);
    }
}

TEST_CASE("loadChunk reports a missing file by path, on one line", "[game][chunk][assets]") {
    const fs::path missing = fs::path(platform::fs::assetRoot()) / "chunks" / "nope.chunk";
    const CaptureStderr capture;
    CHECK_FALSE(game::loadChunk(missing).has_value());
    const std::string err = capture.str();
    INFO(err);
    CHECK(startsWith(err, missing.string() + ": "));
    CHECK(err.find("cannot read file") != std::string::npos);
    CHECK(std::ranges::count(err, '\n') == 1);
}
