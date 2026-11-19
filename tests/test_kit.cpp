// M2.6: game::Kit, the asset table from assets/kit.txt (tools/json2kit.py): bounds and
// collider kind per asset now, mesh file + triangle count for the M3.1 registry. Inline
// fixtures go through temporary files because the parser is reached via load().

#include "game/world/kit.hpp"
#include "support/assets.hpp"
#include "support/capture_stderr.hpp"
#include "support/game_assets.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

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
    "obstacle box indoor\n"
    "light floor_tile_a 0 0.5 0 1 0.9 0.8 3\n";

// Loads `text` as a kit file named `file` into `kit`; on failure returns the stderr line and
// leaves `kit` empty. Kit::load hands out a whole kit or none (M4.19f): there is no half-read
// table for a failed load to leave behind, and the cases below no longer ask for one.
struct LoadResult {
    bool ok{false};
    std::string err;
};

LoadResult loadText(const TempDir& tmp, std::string_view file, std::string_view text, Kit& kit) {
    const fs::path path = tmp.write(file, text);
    CaptureStderr capture;
    const bool ok = assets::loadKit(kit, path);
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
    SECTION("socket is attach for a socket that must be there: a missing one is printed") {
        {
            const CaptureStderr err;
            CHECK(kit.socket("box", "top") == kit.attach("box", "top"));
            CHECK(kit.socket("box", "top").has_value());
            CHECK(err.str().empty());
        }
        const CaptureStderr err;
        CHECK_FALSE(kit.socket("box", "bottom").has_value());
        CHECK_FALSE(kit.attach("box", "bottom").has_value()); // attach itself stays silent
        CHECK(err.str() == "game: box has no 'bottom' attach line\n");
    }
    SECTION("an obstacle line is read into obstacles()") {
        REQUIRE(kit.obstacles().size() == 1);
        CHECK(kit.obstacles()[0].asset == "box");
        CHECK(kit.obstacles()[0].context == game::ObstacleContext::Indoor);
    }
    SECTION("another file is another kit, with nothing of the first") {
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
TEST_CASE("Kit::resolve turns a name or a table of names into asset ids, or says which is missing",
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
    SECTION("one name: its id, the asset's position in the kit, and nothing printed") {
        CHECK(kit.resolve("box", "test") == game::AssetId{0});
        CHECK(kit.resolve("coin", "test") == game::AssetId{1});
        CHECK(kit.resolve("tile", "test") == game::AssetId{2});
        CHECK(capture.str().empty());
    }
    SECTION("one unknown name: nullopt, and the same line the table form prints") {
        CHECK_FALSE(kit.resolve("ghost", "collectibles").has_value());
        CHECK(capture.str() == "game: kit has no asset called 'ghost' for the collectibles\n");
    }
    SECTION("one name in an empty kit: nullopt and the line") {
        const Kit empty;
        CHECK_FALSE(empty.resolve("coin", "collectibles").has_value());
        CHECK(capture.str() == "game: kit has no asset called 'coin' for the collectibles\n");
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
    };
    const std::string good = "asset box models/box.obj 36 0 0 0 1 1 1 box\n";

    SECTION("a number that is not finite is a bad number") {
        rejects(good + "asset far models/far.obj 36 0 0 0 inf 1 1 box\n", "2");
        rejects(good + "asset far models/far.obj 36 nan 0 0 1 1 1 box\n", "2");
        rejects(good + "attach box top 0 inf 0\n", "2");
        rejects(good + "light box 0 1 0 1 1 1 nan\n", "2");
        rejects(good + "light box 0 1 0 inf 1 1 3\n", "2");
    }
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
    SECTION("obstacle lines: after the asset, a known context, a box collider, nothing else") {
        rejects("obstacle box any\n" + good, "1");                      // before its asset
        rejects(good + "obstacle crate any\n", "2");                    // unknown asset
        rejects(good + "obstacle box\n", "2");                          // missing context
        rejects(good + "obstacle box outside\n", "2");                  // unknown context
        rejects(good + "obstacle box 1 any\n", "2");                    // the old lanes column
        rejects(good + "obstacle box any extra\n", "2");                // extra token
        rejects(good + "obstacle box any\nobstacle box indoor\n", "3"); // one line per asset
        rejects(good + "asset coin models/coin.obj 52 0 0 0 1 1 1 sphere 0.3\n" +
                    "obstacle coin any\n",
                "3"); // a sphere collider cannot be an obstacle
        const LoadResult r = loadText(tmp, "bad.txt", good + "obstacle crate any\n", kit);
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
        // An error about the whole file names no line: "<file>: <message>". It used to say
        // line 0, which is not a line.
        for (const LoadResult& r : {empty, comments}) {
            INFO(r.err);
            CHECK(r.err.ends_with("bad.txt: no assets\n"));
            CHECK_FALSE(mentions(r.err, "bad.txt:0"));
        }
    }
    SECTION("a missing file names the path") {
        CaptureStderr capture;
        CHECK_FALSE(assets::loadKit(kit, fs::path("/nonexistent/dir/nope.txt")));
        CHECK(mentions(capture.str(), "nope.txt"));
    }
}

// ------------------------------------------------------------------ the real table
TEST_CASE("assets/kit.txt loads and covers every kit mesh", "[game][kit][assets]") {
    const fs::path root = assets::root();
    Kit kit;
    CaptureStderr capture;
    REQUIRE(assets::loadKit(kit, assets::kitPath()));
    CHECK(capture.str().empty());
    CHECK(kit.assets().size() == 91);

    std::set<std::string> names;
    int triangles = 0;
    for (const KitAsset& a : kit.assets()) {
        INFO(a.name);
        CHECK(&kit.assets()[a.index] == &a); // index is the position, for all 91
        names.insert(a.name);
        triangles += a.triangles;
        CHECK(a.triangles > 0);
        CHECK(fs::is_regular_file(root / a.file)); // the mesh the M3.1 registry will load
        CHECK(a.boundsMax.x >= a.boundsMin.x);
        CHECK(a.boundsMax.y >= a.boundsMin.y);
        CHECK(a.boundsMax.z >= a.boundsMin.z);
        CHECK((a.collider == ColliderKind::Sphere) == (a.radius > 0.0F));
    }
    CHECK(names.size() == 91);
    CHECK(triangles == 11614); // tools/json2kit.py's total, the number M3.1's log should print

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
        CHECK(box->boundsMin == math::Vec3(-0.35F, -0.001F, -0.31F));
        CHECK(box->boundsMax == math::Vec3(0.35F, 0.5F, 0.31F)); // an M3.9 hop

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

    SECTION("the lamps and screens M3.7c lights the rooms with") {
        // Five lit assets: the strip light, the ring light and the lantern hang from the ceiling
        // (offset below the pivot), the iMac and the kiosk glow at their screens. Everything
        // else is dark.
        std::set<std::string> lit;
        for (const KitAsset& a : kit.assets()) {
            if (a.light) {
                lit.insert(a.name);
                CHECK(a.light->radius > 0.0F);
            }
        }
        CHECK(lit ==
              std::set<std::string>{"ceiling_light", "imac", "kiosk", "lantern", "ring_light"});
        const KitAsset* strip = kit.find("ceiling_light");
        REQUIRE(strip != nullptr);
        REQUIRE(strip->light.has_value());
        const game::KitLight stripLight = strip->light.value_or(game::KitLight{});
        CHECK(stripLight.offset == math::Vec3(0.0F, -0.1F, 0.0F));
        CHECK(stripLight.color == math::Vec3(0.84F, 0.8F, 0.71F));
        CHECK(stripLight.radius == 5.0F);
        const KitAsset* lantern = kit.find("lantern");
        REQUIRE(lantern != nullptr);
        REQUIRE(lantern->light.has_value());
        // The glow sits at the body, below the hook.
        CHECK(lantern->light.value_or(game::KitLight{}).offset.y < 0.0F);
    }

    SECTION("the sockets the M3.3 runner rig hangs parts from") {
        // The runner v3's ten (M4.15) and the kitten v2's thirteen (M4.16). The v2 runner's five
        // and the v1 cat's two went with their meshes when the rigs moved over (M4.15a, M4.16a).
        CHECK(kit.attachments().size() == 23);
        for (const char* gone : {"char_torso", "char_head", "char_arm", "char_leg", "cat_body",
                                 "cat_head", "cat_tail"}) {
            INFO(gone);
            CHECK(kit.find(gone) == nullptr);
        }
    }

    SECTION("the runner v3 parts stand on their sockets (M4.15)") {
        // Hip, knee, ankle and the foot's sole add up to the 0.80 m the rig lifts the hips by.
        const std::optional<math::Vec3> hip = kit.attach("runner_pelvis", "hip_l");
        const std::optional<math::Vec3> knee = kit.attach("runner_thigh", "knee");
        const std::optional<math::Vec3> ankle = kit.attach("runner_shin", "ankle");
        const KitAsset* foot = kit.find("runner_foot");
        REQUIRE(hip.has_value());
        REQUIRE(knee.has_value());
        REQUIRE(ankle.has_value());
        REQUIRE(foot != nullptr);
        const float sole = hip.value_or(math::Vec3()).y + knee.value_or(math::Vec3()).y +
                           ankle.value_or(math::Vec3()).y + foot->boundsMin.y;
        CHECK_THAT(sole, Catch::Matchers::WithinAbs(-0.8, 0.005));

        // Every socket the hierarchy needs, each on its parent.
        for (const auto& [asset, point] :
             {std::pair{"runner_pelvis", "waist"}, std::pair{"runner_pelvis", "hip_r"},
              std::pair{"runner_chest", "neck"}, std::pair{"runner_chest", "shoulder_l"},
              std::pair{"runner_chest", "shoulder_r"}, std::pair{"runner_upper_arm", "elbow"},
              std::pair{"runner_forearm", "wrist"}}) {
            INFO(asset << " " << point);
            CHECK(kit.attach(asset, point).has_value());
        }
        for (const char* part : {"runner_head", "runner_hand"}) {
            CHECK(kit.find(part) != nullptr);
        }
    }

    SECTION("the kitten v2 parts stand on their sockets (M4.16)") {
        // With straight legs, both chains add up to the 0.22 m the rig lifts the hips by: hip,
        // knee, hock and the hind paw's sole; waist, shoulder, elbow, wrist and the front paw's.
        const auto y = [&kit](const char* asset, const char* point) {
            const std::optional<math::Vec3> socket = kit.attach(asset, point);
            CHECK(socket.has_value());
            return socket.value_or(math::Vec3()).y;
        };
        const KitAsset* hindPaw = kit.find("kitten_hind_paw");
        const KitAsset* frontPaw = kit.find("kitten_front_paw");
        REQUIRE(hindPaw != nullptr);
        REQUIRE(frontPaw != nullptr);
        const float hindSole = y("kitten_hips", "hip_l") + y("kitten_thigh", "knee") +
                               y("kitten_shank", "hock") + hindPaw->boundsMin.y;
        CHECK_THAT(hindSole, Catch::Matchers::WithinAbs(-0.22, 0.005));
        const float frontSole = y("kitten_hips", "waist") + y("kitten_chest", "shoulder_l") +
                                y("kitten_upper_arm", "elbow") + y("kitten_forearm", "wrist") +
                                frontPaw->boundsMin.y;
        CHECK_THAT(frontSole, Catch::Matchers::WithinAbs(-0.22, 0.005));

        // Every socket the hierarchy needs, each on its parent; the tail's links stand up +y.
        for (const auto& [asset, point] :
             {std::pair{"kitten_hips", "hip_r"}, std::pair{"kitten_hips", "tail"},
              std::pair{"kitten_chest", "neck"}, std::pair{"kitten_chest", "shoulder_r"},
              std::pair{"kitten_tail_base", "mid"}, std::pair{"kitten_tail_mid", "tip"}}) {
            INFO(asset << " " << point);
            CHECK(kit.attach(asset, point).has_value());
        }
        CHECK(y("kitten_tail_base", "mid") > 0.0F);
        CHECK(y("kitten_tail_mid", "tip") > 0.0F);
        for (const char* part : {"kitten_head", "kitten_tail_tip"}) {
            CHECK(kit.find(part) != nullptr);
        }
    }

    SECTION("the obstacles the M3.6 spawner may place") {
        // Twelve kit.json assets with a context, each with a box collider and one lane wide;
        // office and lobby furniture indoor only, street furniture outdoor only. The low bar,
        // the fallen monitor and the speed_gate twin of the turnstile are scenery.
        REQUIRE(kit.obstacles().size() == 12);
        std::set<std::string> obstacleNames;
        for (const game::KitObstacle& o : kit.obstacles()) {
            INFO(o.asset);
            obstacleNames.insert(o.asset);
            const KitAsset* asset = kit.find(o.asset);
            REQUIRE(asset != nullptr);
            CHECK(asset->collider == ColliderKind::Box);
        }
        CHECK(obstacleNames == std::set<std::string>{"banner_stand", "barricade", "barrier", "box",
                                                     "box_stack", "chair_stack", "cone_bar",
                                                     "crate", "kiosk", "menu_board", "poufs",
                                                     "turnstile"});
        CHECK(kit.find("low_bar") != nullptr); // still an asset, no longer spawnable
        CHECK(kit.find("fallen_monitor") != nullptr);
        CHECK(kit.find("speed_gate") != nullptr);
        // By value, Outdoor for a missing name so the checks below fail on it (a FAIL followed
        // by a return is unreachable code to MSVC).
        const auto obstacle = [&](std::string_view name) {
            for (const game::KitObstacle& o : kit.obstacles()) {
                if (o.asset == name) {
                    return o;
                }
            }
            return game::KitObstacle{.asset = std::string(name),
                                     .context = game::ObstacleContext::Outdoor};
        };
        CHECK(obstacle("barrier").context == game::ObstacleContext::Any);
        CHECK(obstacle("turnstile").context == game::ObstacleContext::Any);
        CHECK(obstacle("box_stack").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("chair_stack").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("poufs").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("kiosk").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("banner_stand").context == game::ObstacleContext::Indoor);
        CHECK(obstacle("cone_bar").context == game::ObstacleContext::Outdoor);
        CHECK(obstacle("barricade").context == game::ObstacleContext::Outdoor);
        CHECK(obstacle("menu_board").context == game::ObstacleContext::Outdoor);
        CHECK(obstacle("crate").context == game::ObstacleContext::Any);
        CHECK(obstacle("box").context == game::ObstacleContext::Any);
    }

    SECTION("every obstacle sits in an M3.9 band, so it reads at a glance") {
        // Hop: top 0.5 m, at most 1.0 m deep. Hurdle: top 1.0 m, at most 0.6 m deep. Dodge: top
        // at least 1.8 m. Nothing between 1.05 and 1.8 m, where a piece would look jumpable and
        // not be. tools/json2kit.py --check enforces the same rule on the data.
        std::set<std::string> hops;
        std::set<std::string> hurdles;
        std::set<std::string> dodges;
        for (const game::KitObstacle& o : kit.obstacles()) {
            INFO(o.asset);
            const KitAsset* asset = kit.find(o.asset);
            REQUIRE(asset != nullptr);
            const float top = asset->boundsMax.y;
            const float depth = asset->boundsMax.z - asset->boundsMin.z;
            if (std::fabs(top - 0.5F) <= 0.01F) {
                CHECK(depth <= 1.0F);
                hops.insert(o.asset);
            } else if (std::fabs(top - 1.0F) <= 0.01F) {
                CHECK(depth <= 0.6F + 1e-4F);
                hurdles.insert(o.asset);
            } else {
                CHECK(top >= 1.8F);
                dodges.insert(o.asset);
            }
        }
        CHECK(hops == std::set<std::string>{"box", "cone_bar", "poufs"});
        CHECK(hurdles == std::set<std::string>{"barricade", "barrier", "crate", "turnstile"});
        CHECK(dodges == std::set<std::string>{"banner_stand", "box_stack", "chair_stack", "kiosk",
                                              "menu_board"});
    }

    SECTION("the sockets, by value") {
        for (const game::KitAttachment& a : kit.attachments()) {
            INFO(a.asset << " " << a.point);
            CHECK(kit.find(a.asset) != nullptr);
            CHECK(kit.attach(a.asset, a.point) == a.offset);
        }

        // The runner's root: the hips at the pelvis' own height, a mirror pair, and the waist
        // on its top face.
        const KitAsset* pelvis = kit.find("runner_pelvis");
        REQUIRE(pelvis != nullptr);
        CHECK(kit.attach("runner_pelvis", "waist") == math::Vec3(0.0F, pelvis->boundsMax.y, 0.0F));
        CHECK(kit.attach("runner_pelvis", "hip_l") == math::Vec3(-0.1F, 0.0F, 0.0F));
        CHECK(kit.attach("runner_pelvis", "hip_r") == math::Vec3(0.1F, 0.0F, 0.0F));
        CHECK(kit.attach("runner_chest", "shoulder_l") == math::Vec3(-0.25F, 0.37F, 0.0F));
        CHECK(kit.attach("runner_chest", "shoulder_r") == math::Vec3(0.25F, 0.37F, 0.0F));

        // The limb meshes are modelled hanging from their pivot, with a dome around it: the
        // bounds reach a little above y = 0 and well below it, and the socket is inside them.
        for (const auto& [limb, socket] :
             {std::pair{"runner_upper_arm", "elbow"}, std::pair{"runner_forearm", "wrist"},
              std::pair{"runner_thigh", "knee"}, std::pair{"runner_shin", "ankle"}}) {
            INFO(limb);
            const KitAsset* part = kit.find(limb);
            REQUIRE(part != nullptr);
            CHECK(part->boundsMax.y > 0.0F);
            CHECK(part->boundsMax.y < 0.12F);
            const float end = kit.attach(limb, socket).value_or(math::Vec3()).y;
            CHECK(end < -0.2F);
            CHECK(end > part->boundsMin.y);
        }

        // The kitten's spine: the chest ahead of the hips (+z), the tail behind them.
        CHECK(kit.attach("kitten_hips", "waist") == math::Vec3(0.0F, 0.035F, 0.075F));
        CHECK(kit.attach("kitten_hips", "tail") == math::Vec3(0.0F, 0.05F, -0.08F));
        CHECK_FALSE(kit.attach("runner_head", "neck").has_value()); // the child has no sockets
    }
}

// ------------------------------------------------------------------ M3.7c: light lines
TEST_CASE("Kit::load reads a light line onto the asset it follows", "[game][kit]") {
    const TempDir tmp;
    Kit kit;
    const LoadResult r = loadText(tmp, "fixture.txt", kFixture, kit);
    REQUIRE(r.ok);

    const KitAsset* tile = kit.find("floor_tile_a");
    REQUIRE(tile != nullptr);
    REQUIRE(tile->light.has_value());
    const game::KitLight light = tile->light.value_or(game::KitLight{});
    CHECK(light.offset == math::Vec3(0.0F, 0.5F, 0.0F));
    CHECK(light.color == math::Vec3(1.0F, 0.9F, 0.8F));
    CHECK(light.radius == 3.0F);
    // Only the asset the line names.
    REQUIRE(kit.find("box") != nullptr);
    CHECK_FALSE(kit.find("box")->light.has_value());
    REQUIRE(kit.find("coin") != nullptr);
    CHECK_FALSE(kit.find("coin")->light.has_value());

    SECTION("another file is another kit: the light does not carry over") {
        const LoadResult again =
            loadText(tmp, "plain.txt", "asset box models/box.obj 36 0 0 0 1 1 1 box\n", kit);
        REQUIRE(again.ok);
        REQUIRE(kit.find("box") != nullptr);
        CHECK_FALSE(kit.find("box")->light.has_value());
    }
}

TEST_CASE("Kit::load rejects a bad light line with name:line", "[game][kit]") {
    const TempDir tmp;
    Kit kit;
    const auto rejects = [&](std::string_view text, std::string_view expectLine) {
        const LoadResult r = loadText(tmp, "bad.txt", text, kit);
        INFO(r.err);
        CHECK_FALSE(r.ok);
        CHECK(mentions(r.err, std::string("bad.txt:") + std::string(expectLine) + ":"));
    };
    const std::string box = "asset box models/box.obj 36 0 0 0 1 1 1 box\n";
    const std::string crate = "asset crate models/crate.obj 156 0 0 0 1 1 1 box\n";
    const std::string light = "light box 0 1 0 1 1 1 2\n";

    SECTION("before any asset") {
        rejects(light + box, "1");
    }
    SECTION("for an asset that is not the last one, or an unknown one") {
        rejects(box + crate + light, "3");
        rejects(box + "light crate 0 1 0 1 1 1 2\n", "2");
        const LoadResult r = loadText(tmp, "bad.txt", box + crate + light, kit);
        CHECK(mentions(r.err, "asset"));
    }
    SECTION("twice for one asset") {
        rejects(box + light + light, "3");
    }
    SECTION("the radius must be positive") {
        rejects(box + "light box 0 1 0 1 1 1 0\n", "2");
        rejects(box + "light box 0 1 0 1 1 1 -2\n", "2");
    }
    SECTION("exactly an offset, a color and a radius") {
        rejects(box + "light\n", "2");
        rejects(box + "light box\n", "2");
        rejects(box + "light box 0 1 0\n", "2");
        rejects(box + "light box 0 1 0 1 1 1\n", "2");
        rejects(box + "light box 0 one 0 1 1 1 2\n", "2");
        rejects(box + "light box 0 1 0 1 1 1 2 extra\n", "2");
    }
    SECTION("attach lines may sit between the asset and its light") {
        const LoadResult r = loadText(tmp, "ok.txt", box + "attach box top 0 1 0\n" + light, kit);
        REQUIRE(r.ok);
        REQUIRE(kit.find("box") != nullptr);
        CHECK(kit.find("box")->light.has_value());
    }
}

// ------------------------------------------------------------------ M4.19f: the factory pair
// Kit::parse works on text and Kit::load reads a file for it, as engine::Font does. Both return
// a whole kit or nullopt: the two-phase `Kit kit; kit.load(path)` is gone.
namespace {

// The kit inside `kit`; aborts when there is none. The type is move-only, so there is no
// value_or, and clang-tidy does not take a REQUIRE for a check of the optional.
Kit unwrap(std::optional<Kit> kit) {
    if (!kit) {
        std::abort();
    }
    return std::move(*kit);
}

} // namespace

TEST_CASE("Kit::parse reads a kit from text and labels its diagnostics with the name it is given",
          "[game][kit]") {
    SECTION("the fixture, with no file behind it") {
        const CaptureStderr capture;
        std::optional<Kit> parsed = Kit::parse(kFixture, "fixture.txt");
        CHECK(capture.str().empty());
        REQUIRE(parsed.has_value());
        const Kit kit = unwrap(std::move(parsed));
        CHECK(kit.assets().size() == 3);
        CHECK(kit.obstacles().size() == 1);
        CHECK(kit.attach("box", "top").has_value());
        REQUIRE(kit.find("floor_tile_a") != nullptr);
        CHECK(kit.find("floor_tile_a")->light.has_value());
    }
    SECTION("a bad line gives no kit, and one line that names the text and the line") {
        const CaptureStderr capture;
        const std::optional<Kit> kit = Kit::parse("asset box models/box.obj 36 0 0 0 1 1 1 "
                                                  "box\nasset box models/b.obj 1 0 0 0 1 1 1 box\n",
                                                  "twice.txt");
        CHECK_FALSE(kit.has_value());
        CHECK(capture.str().starts_with("twice.txt:2: "));
        CHECK(capture.str().ends_with("\n"));
        CHECK(std::ranges::count(capture.str(), '\n') == 1);
    }
    SECTION("text without an asset gives no kit, and an error about the whole text") {
        for (const std::string_view text : {"", "# nothing\n\n", "\n\n\n"}) {
            const CaptureStderr capture;
            CHECK_FALSE(Kit::parse(text, "empty.txt").has_value());
            CHECK(capture.str() == "empty.txt: no assets\n");
        }
    }
    SECTION("load is parse on a file's text, labelled with the path") {
        const TempDir tmp;
        const fs::path path = tmp.write("kit.txt", kFixture);
        const Kit loaded = unwrap(Kit::load(path));
        const Kit parsed = unwrap(Kit::parse(kFixture, "kit.txt"));
        REQUIRE(loaded.assets().size() == parsed.assets().size());
        for (std::size_t i = 0; i < loaded.assets().size(); ++i) {
            CHECK(loaded.assets()[i].name == parsed.assets()[i].name);
            CHECK(loaded.assets()[i].index == parsed.assets()[i].index);
        }
        const CaptureStderr capture;
        CHECK_FALSE(Kit::load(tmp.write("bad.txt", "aset\n")).has_value());
        CHECK(capture.str().find("bad.txt:1: ") != std::string::npos);
    }
}

TEST_CASE("Kit is move-only, and a move keeps every asset where the placements point",
          "[game][kit]") {
    // A Placement and an obstacle spec hold a `const KitAsset*` into the kit. Game::create loads
    // the kit, resolves the chunks against it and then moves it into the Game: the records must
    // not move. A copy would leave every pointer in the kit it was copied from, so there is none.
    STATIC_CHECK_FALSE(std::is_copy_constructible_v<Kit>);
    STATIC_CHECK_FALSE(std::is_copy_assignable_v<Kit>);
    STATIC_CHECK(std::is_nothrow_move_constructible_v<Kit>);
    STATIC_CHECK(std::is_nothrow_move_assignable_v<Kit>);
    STATIC_CHECK(std::is_default_constructible_v<Kit>); // an empty kit: no assets

    SECTION("move construction, as Game::create does it") {
        Kit source = unwrap(Kit::parse(kFixture, "fixture.txt"));
        const KitAsset* box = source.find("box");
        const KitAsset* tile = source.find("floor_tile_a");
        REQUIRE(box != nullptr);
        REQUIRE(tile != nullptr);
        const Kit kit(std::move(source));
        CHECK(kit.find("box") == box);
        CHECK(kit.find("floor_tile_a") == tile);
        CHECK(box->name == "box"); // and the record is still whole
    }
    SECTION("move assignment, as a test that loads into one kit does it") {
        Kit source = unwrap(Kit::parse(kFixture, "fixture.txt"));
        const KitAsset* box = source.find("box");
        const KitAsset* tile = source.find("floor_tile_a");
        REQUIRE(box != nullptr);
        REQUIRE(tile != nullptr);
        Kit kit;
        CHECK(kit.assets().empty());
        kit = std::move(source);
        CHECK(kit.find("box") == box);
        CHECK(kit.find("floor_tile_a") == tile);
        CHECK(kit.assets().size() == 3);
    }
}
