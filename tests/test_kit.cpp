// M2.6: game::Kit, the asset table from assets/kit.txt (tools/json2kit.py): bounds and
// collider kind per asset now, mesh file + triangle count for the M3.1 registry. Inline
// fixtures go through temporary files because the parser is reached via load().

#include "game/kit.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;
using game::ColliderKind;
using game::Kit;
using game::KitAsset;

namespace {

constexpr std::string_view kFixture =
    "# a hand-written kit\n"
    "asset box models/box.obj 36 -0.3 -0.001 -0.31 0.3 0.605 0.31 box\n"
    "\n"
    "asset coin models/coin.obj 52 -0.277 -0.307 -0.04 0.277 0.247 0.06 sphere 0.3\n"
    "asset floor_tile_a models/floor_tile_a.obj 12 -1 -0.1 -1 1 0 1 none\n"
    "attach box top 0 0.605 0\n"
    "attach box side_l -0.3 0.3 0\n"
    "obstacle box 1 indoor\n";

// Scratch files live in a unique per-process directory under the system temp dir.
class TempDir {
public:
    TempDir() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir_ = fs::temp_directory_path() / ("42run-test_kit-" + std::to_string(stamp));
        fs::create_directories(dir_);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    [[nodiscard]] fs::path write(std::string_view name, std::string_view text) const {
        const fs::path path = dir_ / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
        return path;
    }

private:
    fs::path dir_;
};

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

// Loads `text` as a kit file named `file`; on failure returns the stderr line.
struct LoadResult {
    bool ok{false};
    std::string err;
};

LoadResult loadText(const TempDir& tmp, std::string_view file, std::string_view text, Kit& kit) {
    const fs::path path = tmp.write(file, text);
    CaptureStderr capture;
    const bool ok = kit.load(path);
    return {.ok = ok, .err = capture.str()};
}

bool mentions(const std::string& err, std::string_view needle) {
    return err.find(needle) != std::string::npos;
}

} // namespace

// ------------------------------------------------------------------ grammar
TEST_CASE("Kit::load reads name, file, triangles, bounds and collider", "[game][kit]") {
    const TempDir tmp;
    Kit kit;
    const LoadResult r = loadText(tmp, "fixture.txt", kFixture, kit);
    INFO(r.err);
    REQUIRE(r.ok);
    REQUIRE(kit.assets().size() == 3);

    const KitAsset& box = kit.assets()[0];
    CHECK(box.name == "box");
    CHECK(box.file == "models/box.obj");
    CHECK(box.triangles == 36);
    CHECK(box.boundsMin == math::Vec3(-0.3F, -0.001F, -0.31F));
    CHECK(box.boundsMax == math::Vec3(0.3F, 0.605F, 0.31F));
    CHECK(box.collider == ColliderKind::Box);

    const KitAsset& coin = kit.assets()[1];
    CHECK(coin.collider == ColliderKind::Sphere);
    CHECK(coin.radius == 0.3F);
    CHECK(coin.boundsMin.y == -0.307F); // asymmetric bounds survive as given

    const KitAsset& tile = kit.assets()[2];
    CHECK(tile.collider == ColliderKind::None);
    CHECK(tile.radius == 0.0F);

    SECTION("find is by exact name and returns pointers into the table") {
        REQUIRE(kit.find("coin") != nullptr);
        CHECK(kit.find("coin") == &kit.assets()[1]);
        CHECK(kit.find("co") == nullptr);
        CHECK(kit.find("COIN") == nullptr);
        CHECK(kit.find("") == nullptr);
    }
    SECTION("file order is preserved: M3.1 indexes meshes by position") {
        CHECK(kit.assets()[0].name == "box");
        CHECK(kit.assets()[2].name == "floor_tile_a");
    }
    SECTION("every asset carries its own position as index, the id of its mesh") {
        for (std::size_t i = 0; i < kit.assets().size(); ++i) {
            INFO(kit.assets()[i].name);
            CHECK(kit.assets()[i].index == i);
        }
        REQUIRE(kit.find("coin") != nullptr);
        CHECK(kit.find("coin")->index == 1);
    }
    SECTION("attach resolves a socket by asset and point, in model space") {
        REQUIRE(kit.attachments().size() == 2);
        CHECK(kit.attachments()[0].asset == "box");
        CHECK(kit.attachments()[0].point == "top");
        CHECK(kit.attachments()[0].offset == math::Vec3(0.0F, 0.605F, 0.0F));

        const std::optional<math::Vec3> top = kit.attach("box", "top");
        CHECK(top == math::Vec3(0.0F, 0.605F, 0.0F)); // optional == value: no deref needed
        CHECK(kit.attach("box", "side_l") == math::Vec3(-0.3F, 0.3F, 0.0F));

        CHECK_FALSE(kit.attach("box", "bottom").has_value()); // unknown point
        CHECK_FALSE(kit.attach("coin", "top").has_value());   // right point, other asset
        CHECK_FALSE(kit.attach("crate", "top").has_value());  // unknown asset
        CHECK_FALSE(kit.attach("box", "Top").has_value());    // exact match only
    }
    SECTION("an obstacle line is read into obstacles()") {
        REQUIRE(kit.obstacles().size() == 1);
        CHECK(kit.obstacles()[0].asset == "box");
        CHECK(kit.obstacles()[0].lanes == 1);
        CHECK(kit.obstacles()[0].context == game::ObstacleContext::Indoor);
    }
    SECTION("loading again replaces the table and its sockets") {
        const LoadResult again =
            loadText(tmp, "one.txt", "asset box models/box.obj 36 0 0 0 1 1 1 box\n", kit);
        REQUIRE(again.ok);
        CHECK(kit.assets().size() == 1);
        CHECK(kit.attachments().empty());
        CHECK(kit.obstacles().empty());
        CHECK_FALSE(kit.attach("box", "top").has_value());
    }
}

// ------------------------------------------------------------------ errors: name:line
TEST_CASE("Kit::resolve turns a table of names into asset ids, or says which one is missing",
          "[game][kit]") {
    const TempDir tmp;
    Kit kit;
    REQUIRE(loadText(tmp, "three.txt",
                     "asset box models/box.obj 36 -0.3 0 -0.3 0.3 0.6 0.3 box\n"
                     "asset coin models/coin.obj 24 -0.3 0 -0.05 0.3 0.6 0.05 sphere 0.3\n"
                     "asset tile models/tile.obj 12 -1 -0.1 -1 1 0 1 none\n",
                     kit)
                .ok);
    CaptureStderr capture;

    SECTION("in the order asked, repeats allowed") {
        constexpr std::array<std::string_view, 4> names{"tile", "box", "tile", "coin"};
        std::array<game::AssetId, 4> ids{99, 99, 99, 99};
        CHECK(kit.resolve(names, ids, "test"));
        CHECK(ids == std::array<game::AssetId, 4>{2, 0, 2, 1});
        CHECK(capture.str().empty());
    }
    SECTION("an unknown name: false, one line naming it and the owner") {
        constexpr std::array<std::string_view, 3> names{"box", "ghost", "also_missing"};
        std::array<game::AssetId, 3> ids{99, 99, 99};
        CHECK_FALSE(kit.resolve(names, ids, "rig"));
        CHECK(capture.str() == "game: kit has no asset called 'ghost' for the rig\n");
        CHECK(ids[0] == 0); // filled up to the failure; the caller must not use the rest
    }
    SECTION("nothing to resolve is fine") {
        CHECK(kit.resolve({}, {}, "test"));
        CHECK(capture.str().empty());
    }
    SECTION("an empty kit resolves nothing") {
        const Kit empty;
        constexpr std::array<std::string_view, 1> names{"box"};
        std::array<game::AssetId, 1> ids{};
        CHECK_FALSE(empty.resolve(names, ids, "test"));
        CHECK(capture.str().find("'box'") != std::string::npos);
    }
}

TEST_CASE("Kit::load rejects a bad line with name:line", "[game][kit]") {
    const TempDir tmp;
    Kit kit;
    const auto rejects = [&](std::string_view text, std::string_view expectLine) {
        const LoadResult r = loadText(tmp, "bad.txt", text, kit);
        INFO(r.err);
        CHECK_FALSE(r.ok);
        CHECK(mentions(r.err, std::string("bad.txt:") + std::string(expectLine) + ":"));
        CHECK(kit.assets().empty()); // a failed load leaves no partial table behind
        CHECK(kit.attachments().empty());
        CHECK(kit.obstacles().empty());
    };
    const std::string good = "asset box models/box.obj 36 0 0 0 1 1 1 box\n";

    SECTION("unknown keyword, named") {
        rejects(good + "aset box models/box.obj 36 0 0 0 1 1 1 box\n", "2");
        const LoadResult r = loadText(tmp, "bad.txt", "mesh box m.obj 1 0 0 0 1 1 1 box\n", kit);
        CHECK(mentions(r.err, "mesh"));
    }
    SECTION("missing fields") {
        rejects("asset\n", "1");
        rejects("asset box\n", "1");
        rejects("asset box models/box.obj\n", "1");
        rejects("asset box models/box.obj 36 0 0 0 1 1\n", "1");   // five bounds
        rejects("asset box models/box.obj 36 0 0 0 1 1 1\n", "1"); // no collider
    }
    SECTION("bad numbers") {
        rejects("asset box models/box.obj thirty 0 0 0 1 1 1 box\n", "1");
        rejects("asset box models/box.obj 36x 0 0 0 1 1 1 box\n", "1");
        rejects("asset box models/box.obj 0 0 0 0 1 1 1 box\n", "1");  // zero triangles
        rejects("asset box models/box.obj -5 0 0 0 1 1 1 box\n", "1"); // negative
        rejects("asset box models/box.obj 36 0 0 z 1 1 1 box\n", "1");
    }
    SECTION("bounds with max below min") {
        rejects("asset box models/box.obj 36 0 0 0 -1 1 1 box\n", "1");
        rejects("asset box models/box.obj 36 0 2 0 1 1 1 box\n", "1");
    }
    SECTION("collider kinds") {
        rejects("asset box models/box.obj 36 0 0 0 1 1 1 cube\n", "1");
        rejects("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere\n", "1");    // no radius
        rejects("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0\n", "1");  // zero radius
        rejects("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere -1\n", "1"); // negative
        rejects("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere big\n", "1");
        rejects("asset box models/box.obj 36 0 0 0 1 1 1 box 0.5\n", "1"); // radius on a box
        rejects("asset box models/box.obj 36 0 0 0 1 1 1 none 0.5\n", "1");
    }
    SECTION("trailing fields") {
        rejects("asset box models/box.obj 36 0 0 0 1 1 1 box extra\n", "1");
        rejects("asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0.3 extra\n", "1");
    }
    SECTION("duplicate names") {
        rejects(good + "asset box models/box.obj 36 0 0 0 1 1 1 box\n", "2");
    }
    SECTION("attach must follow its asset's line") {
        rejects("attach box top 0 1 0\n" + good, "1");
        rejects(good + "attach crate top 0 1 0\n", "2");
        const LoadResult r = loadText(tmp, "bad.txt", good + "attach crate top 0 1 0\n", kit);
        CHECK(mentions(r.err, "asset"));
    }
    SECTION("attach takes a point and exactly three numbers") {
        rejects(good + "attach\n", "2");
        rejects(good + "attach box\n", "2");
        rejects(good + "attach box top\n", "2");
        rejects(good + "attach box top 0 1\n", "2");
        rejects(good + "attach box top 0 one 0\n", "2");
        rejects(good + "attach box top 0 1 0 0\n", "2");
    }
    SECTION("obstacle lines: after the asset, 1 or 2 lanes, a known context, a box collider") {
        rejects("obstacle box 1 any\n" + good, "1");       // before its asset
        rejects(good + "obstacle crate 1 any\n", "2");     // unknown asset
        rejects(good + "obstacle box\n", "2");             // missing lanes
        rejects(good + "obstacle box 1\n", "2");           // missing context
        rejects(good + "obstacle box 0 any\n", "2");       // lanes out of range
        rejects(good + "obstacle box 3 any\n", "2");       // a three-lane piece blocks every lane
        rejects(good + "obstacle box two any\n", "2");     // not a number
        rejects(good + "obstacle box 1 outside\n", "2");   // unknown context
        rejects(good + "obstacle box 1 any extra\n", "2"); // extra token
        rejects(good + "obstacle box 1 any\nobstacle box 2 indoor\n", "3"); // one line per asset
        rejects(good + "asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0.3\n" +
                    "obstacle coin 1 any\n",
                "3"); // a sphere collider cannot be an obstacle
        const LoadResult r = loadText(tmp, "bad.txt", good + "obstacle crate 1 any\n", kit);
        CHECK(mentions(r.err, "obstacle")); // the reason names the line kind
    }
    SECTION("duplicate attach points, but the same point on another asset is fine") {
        rejects(good + "attach box top 0 1 0\nattach box top 0 2 0\n", "3");
        const std::string two = good + "asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0.3\n";
        const LoadResult r =
            loadText(tmp, "ok.txt", two + "attach box top 0 1 0\nattach coin top 0 2 0\n", kit);
        INFO(r.err);
        CHECK(r.ok);
        CHECK(kit.attachments().size() == 2);
        CHECK(kit.attach("coin", "top") == math::Vec3(0.0F, 2.0F, 0.0F));
    }
    SECTION("an empty or comment-only file has no assets") {
        const LoadResult empty = loadText(tmp, "bad.txt", "", kit);
        CHECK_FALSE(empty.ok);
        CHECK(mentions(empty.err, "bad.txt"));
        const LoadResult comments = loadText(tmp, "bad.txt", "# nothing\n\n", kit);
        CHECK_FALSE(comments.ok);
        CHECK(mentions(comments.err, "bad.txt"));
    }
    SECTION("a missing file names the path") {
        CaptureStderr capture;
        CHECK_FALSE(kit.load(fs::path("/nonexistent/dir/nope.txt")));
        CHECK(mentions(capture.str(), "nope.txt"));
    }
}

// ------------------------------------------------------------------ the real table
TEST_CASE("assets/kit.txt loads and covers every kit mesh", "[game][kit][assets]") {
    const fs::path root = platform::fs::assetRoot();
    Kit kit;
    CaptureStderr capture;
    REQUIRE(kit.load(root / "kit.txt"));
    CHECK(capture.str().empty());
    CHECK(kit.assets().size() == 46);

    std::set<std::string> names;
    int triangles = 0;
    for (const KitAsset& a : kit.assets()) {
        INFO(a.name);
        CHECK(&kit.assets()[a.index] == &a); // index is the position, for all 46
        names.insert(a.name);
        triangles += a.triangles;
        CHECK(a.triangles > 0);
        CHECK(fs::is_regular_file(root / a.file)); // the mesh the M3.1 registry will load
        CHECK(a.boundsMax.x >= a.boundsMin.x);
        CHECK(a.boundsMax.y >= a.boundsMin.y);
        CHECK(a.boundsMax.z >= a.boundsMin.z);
        CHECK((a.collider == ColliderKind::Sphere) == (a.radius > 0.0F));
    }
    CHECK(names.size() == 46);
    CHECK(triangles == 3628); // tools/json2kit.py's total, the number M3.1's log should print

    // Every model file has an entry and vice versa.
    std::set<std::string> models;
    for (const fs::directory_entry& e : fs::directory_iterator(root / "models")) {
        if (e.path().extension() == ".obj") {
            models.insert(e.path().stem().string());
        }
    }
    CHECK(models == names);

    SECTION("the values collision relies on") {
        const KitAsset* box = kit.find("box");
        REQUIRE(box != nullptr);
        CHECK(box->collider == ColliderKind::Box);
        CHECK(box->boundsMin == math::Vec3(-0.3F, -0.001F, -0.31F));
        CHECK(box->boundsMax == math::Vec3(0.3F, 0.605F, 0.31F));

        const KitAsset* coin = kit.find("coin");
        REQUIRE(coin != nullptr);
        CHECK(coin->collider == ColliderKind::Sphere);
        CHECK(coin->radius == 0.3F);

        const KitAsset* tile = kit.find("floor_tile_a");
        REQUIRE(tile != nullptr);
        CHECK(tile->collider == ColliderKind::None);
        CHECK(tile->boundsMax.y == 0.0F); // the walkable surface is y = 0

        const KitAsset* stairs = kit.find("stairs");
        REQUIRE(stairs != nullptr);
        CHECK(stairs->collider == ColliderKind::None); // a ramp, never a hit (exit_y in M3)
    }

    SECTION("the sockets the M3.3 character rig hangs parts from") {
        CHECK(kit.attachments().size() == 7);
    }

    SECTION("the obstacles the M3.6 spawner may place") {
        // Eight kit.json assets of the obstacles category, each with a box collider; the low bar
        // is the one two-lane piece, the turnstile is outdoor only, office furniture indoor only.
        REQUIRE(kit.obstacles().size() == 8);
        std::set<std::string> obstacleNames;
        for (const game::KitObstacle& o : kit.obstacles()) {
            INFO(o.asset);
            obstacleNames.insert(o.asset);
            const KitAsset* asset = kit.find(o.asset);
            REQUIRE(asset != nullptr);
            CHECK(asset->collider == ColliderKind::Box);
            CHECK((o.lanes == 1 || o.lanes == 2));
        }
        CHECK(obstacleNames == std::set<std::string>{"barrier", "box", "box_stack", "chair_stack",
                                                     "crate", "fallen_monitor", "low_bar",
                                                     "turnstile"});
        // By value, with lanes 0 for a missing name so the checks below fail on it (a FAIL
        // followed by a return is unreachable code to MSVC).
        const auto obstacle = [&](std::string_view name) {
            for (const game::KitObstacle& o : kit.obstacles()) {
                if (o.asset == name) {
                    return o;
                }
            }
            return game::KitObstacle{
                .asset = std::string(name), .lanes = 0, .context = game::ObstacleContext::Any};
        };
        CHECK(obstacle("low_bar").lanes == 2);
        CHECK(obstacle("low_bar").context == game::ObstacleContext::Any);
        CHECK(obstacle("barrier").lanes == 1);
        CHECK(obstacle("turnstile").context == game::ObstacleContext::Outdoor);
        CHECK(obstacle("box_stack").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("chair_stack").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("fallen_monitor").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("crate").context == game::ObstacleContext::Any);
        CHECK(obstacle("box").context == game::ObstacleContext::Any);
        // Heights the jump rule will sort: 1 m and under are jumpable at a 1.25 m apex, the two
        // stacks are not (kit bounds, model space).
        CHECK(kit.find("crate")->boundsMax.y <= 1.05F);
        CHECK(kit.find("turnstile")->boundsMax.y <= 1.05F);
        CHECK(kit.find("box_stack")->boundsMax.y > 1.05F);
        CHECK(kit.find("chair_stack")->boundsMax.y > 1.05F);
        for (const game::KitAttachment& a : kit.attachments()) {
            INFO(a.asset << " " << a.point);
            CHECK(kit.find(a.asset) != nullptr);
            CHECK(kit.attach(a.asset, a.point) == a.offset);
        }

        // char_torso: the neck sits on the top face, shoulders and hips are mirror pairs.
        const KitAsset* torso = kit.find("char_torso");
        REQUIRE(torso != nullptr);
        CHECK(kit.attach("char_torso", "neck") == math::Vec3(0.0F, torso->boundsMax.y, 0.0F));
        CHECK(kit.attach("char_torso", "shoulder_l") == math::Vec3(-0.31F, 0.52F, 0.0F));
        CHECK(kit.attach("char_torso", "shoulder_r") == math::Vec3(0.31F, 0.52F, 0.0F));
        CHECK(kit.attach("char_torso", "hip_l") == math::Vec3(-0.13F, 0.0F, 0.0F));
        CHECK(kit.attach("char_torso", "hip_r") == math::Vec3(0.13F, 0.0F, 0.0F));
        CHECK(torso->boundsMin.y == 0.0F); // so the legs hang from the torso's base

        // The limb meshes are modelled hanging from their pivot: bounds end at y = 0.
        for (const char* limb : {"char_arm", "char_leg"}) {
            const KitAsset* part = kit.find(limb);
            REQUIRE(part != nullptr);
            CHECK(part->boundsMax.y == 0.0F);
            CHECK(part->boundsMin.y < -0.6F);
        }

        // cat_body: head forward (+z), tail back.
        CHECK(kit.attach("cat_body", "neck") == math::Vec3(0.0F, 0.32F, 0.2F));
        CHECK(kit.attach("cat_body", "tail") == math::Vec3(0.0F, 0.3F, -0.26F));
        CHECK_FALSE(kit.attach("char_head", "neck").has_value()); // the child has no sockets
    }
}
