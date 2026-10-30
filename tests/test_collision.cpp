// M2.6: game::collision. Pure math on hand-built kit assets, placements and chunk slots: strict
// AABB overlap, sphere-vs-box, placement boxes under rotation and scale, the player box with
// its skin, and the findHit scenarios from PLAN.md (miss, lane hit, jump-over, land-on-top,
// hit in the next chunk). No GL, no files.

#include "game/chunk.hpp"
#include "game/collision.hpp"
#include "game/input.hpp"
#include "game/kit.hpp"
#include "game/player.hpp"
#include "game/track.hpp"
#include "support/alloc_counter.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <optional>
#include <span>
#include <sstream>
#include <string>

using game::Aabb;
using game::ChunkPrefab;
using game::ColliderKind;
using game::Hit;
using game::Input;
using game::KitAsset;
using game::PlacedChunk;
using game::Placement;
using game::Player;
using game::Sphere;
using game::Track;

namespace Catch {
template <>
struct StringMaker<math::Vec3> {
    static std::string convert(const math::Vec3& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ", " << v.z << ")";
        return out.str();
    }
};
template <>
struct StringMaker<Aabb> {
    static std::string convert(const Aabb& b) {
        return "[" + StringMaker<math::Vec3>::convert(b.min) + " .. " +
               StringMaker<math::Vec3>::convert(b.max) + "]";
    }
};
} // namespace Catch

namespace {

constexpr float kTol = 1e-4F;
constexpr float kDt = 1.0F / 60.0F;

bool approx(const math::Vec3& a, const math::Vec3& b, float tol = kTol) {
    return std::fabs(a.x - b.x) <= tol && std::fabs(a.y - b.y) <= tol &&
           std::fabs(a.z - b.z) <= tol;
}
bool approx(const Aabb& a, const Aabb& b, float tol = kTol) {
    return approx(a.min, b.min, tol) && approx(a.max, b.max, tol);
}

Aabb box(float x0, float y0, float z0, float x1, float y1, float z1) {
    return Aabb{.min = math::Vec3(x0, y0, z0), .max = math::Vec3(x1, y1, z1)};
}

// The kit's `box`: 0.6 x 0.606 x 0.62, bottom-centre pivot (the -0.001 is the kit's z-fight guard).
KitAsset boxAsset() {
    return KitAsset{.name = "box",
                    .file = "models/box.obj",
                    .triangles = 36,
                    .boundsMin = math::Vec3(-0.3F, -0.001F, -0.31F),
                    .boundsMax = math::Vec3(0.3F, 0.605F, 0.31F),
                    .collider = ColliderKind::Box,
                    .radius = 0.0F};
}

// A deliberately asymmetric asset: 2 m along +x, 1 m up, 1 m along +z, pivot at its corner.
KitAsset cornerAsset() {
    return KitAsset{.name = "corner",
                    .file = "models/corner.obj",
                    .triangles = 12,
                    .boundsMin = math::Vec3(0.0F, 0.0F, 0.0F),
                    .boundsMax = math::Vec3(2.0F, 1.0F, 1.0F),
                    .collider = ColliderKind::Box,
                    .radius = 0.0F};
}

Placement place(const KitAsset* asset, float x, float y, float z, float rotY = 0.0F,
                float scale = 1.0F) {
    return Placement{.assetName = asset != nullptr ? asset->name : std::string{},
                     .position = math::Vec3(x, y, z),
                     .rotY = rotY,
                     .scale = scale,
                     .kitAsset = asset,
                     .meshId = std::nullopt};
}

// The player box exactly as the engine should compute it: kSize centred on (x, z), standing on
// y, shrunk by the skin on every side.
Aabb expectedPlayerBox(float x, float y, float z) {
    const float hw = (Player::kSize.x * 0.5F) - game::kPlayerSkin;
    const float hd = (Player::kSize.z * 0.5F) - game::kPlayerSkin;
    return box(x - hw, y + game::kPlayerSkin, z - hd, x + hw,
               y + Player::kSize.y - game::kPlayerSkin, z + hd);
}

} // namespace

// ------------------------------------------------------------------ Aabb
TEST_CASE("Aabb::overlaps is strict on every axis", "[game][collision]") {
    const Aabb a = box(0, 0, 0, 1, 1, 1);

    CHECK(a.overlaps(a));
    CHECK(a.overlaps(box(0.5F, 0.5F, 0.5F, 2, 2, 2)));
    CHECK(a.overlaps(box(-1, -1, -1, 0.1F, 0.1F, 0.1F)));
    CHECK(a.overlaps(box(0.2F, 0.2F, 0.2F, 0.8F, 0.8F, 0.8F))); // fully inside
    CHECK(box(0.2F, 0.2F, 0.2F, 0.8F, 0.8F, 0.8F).overlaps(a));

    SECTION("touching faces do not overlap") {
        CHECK_FALSE(a.overlaps(box(1, 0, 0, 2, 1, 1)));  // shares the x = 1 face
        CHECK_FALSE(a.overlaps(box(0, 1, 0, 1, 2, 1)));  // sits exactly on top
        CHECK_FALSE(a.overlaps(box(0, 0, -1, 1, 1, 0))); // shares the z = 0 face
        CHECK_FALSE(a.overlaps(box(1, 1, 1, 2, 2, 2)));  // corner to corner
    }
    SECTION("separated on one axis only is enough to miss") {
        CHECK_FALSE(a.overlaps(box(1.01F, 0, 0, 2, 1, 1)));
        CHECK_FALSE(a.overlaps(box(0, 1.01F, 0, 1, 2, 1)));
        CHECK_FALSE(a.overlaps(box(0, 0, 1.01F, 1, 1, 2)));
        CHECK_FALSE(a.overlaps(box(0, 0, -2, 1, 1, -0.01F)));
    }
    SECTION("symmetric") {
        const Aabb b = box(0.9F, -0.5F, 0.5F, 3, 0.5F, 3);
        CHECK(a.overlaps(b) == b.overlaps(a));
    }
}

TEST_CASE("intersects(Aabb, Sphere) uses the closest point of the box", "[game][collision]") {
    const Aabb a = box(0, 0, 0, 1, 1, 1);
    CHECK(game::intersects(a, Sphere{.center = math::Vec3(0.5F, 0.5F, 0.5F), .radius = 0.1F}));
    CHECK(game::intersects(a, Sphere{.center = math::Vec3(1.2F, 0.5F, 0.5F), .radius = 0.3F}));
    CHECK_FALSE(
        game::intersects(a, Sphere{.center = math::Vec3(1.4F, 0.5F, 0.5F), .radius = 0.3F}));
    // Corner: the closest point is the corner, distance is sqrt(3 * 0.2^2) = 0.346.
    CHECK(game::intersects(a, Sphere{.center = math::Vec3(1.2F, 1.2F, 1.2F), .radius = 0.35F}));
    CHECK_FALSE(
        game::intersects(a, Sphere{.center = math::Vec3(1.2F, 1.2F, 1.2F), .radius = 0.34F}));
    // A sphere that swallows the box.
    CHECK(game::intersects(a, Sphere{.center = math::Vec3(0.5F, 0.5F, 0.5F), .radius = 5.0F}));
}

// ------------------------------------------------------------------ placement boxes
TEST_CASE("placementAabb scales about the pivot and offsets into the chunk", "[game][collision]") {
    const KitAsset asset = boxAsset();

    SECTION("unit scale at the chunk's entry edge") {
        const Placement p = place(&asset, 0, 0, 0);
        const Aabb b = game::placementAabb(p, 12.0F, 0.0F);
        CHECK(approx(b, box(-0.3F, -0.001F, 12.0F - 0.31F, 0.3F, 0.605F, 12.0F + 0.31F)));
    }
    SECTION("scale 1.67 grows upward from the base, not about the centre") {
        const Placement p = place(&asset, 2, 0, -5, 0, 1.67F);
        const Aabb b = game::placementAabb(p, 12.0F, 0.0F);
        CHECK_THAT(b.min.y, Catch::Matchers::WithinAbs(-0.001 * 1.67, 1e-4));
        CHECK_THAT(b.max.y, Catch::Matchers::WithinAbs(0.605 * 1.67, 1e-4));
        CHECK_THAT(b.min.x, Catch::Matchers::WithinAbs(2.0 - (0.3 * 1.67), 1e-4));
        CHECK_THAT(b.max.x, Catch::Matchers::WithinAbs(2.0 + (0.3 * 1.67), 1e-4));
        CHECK_THAT(b.min.z, Catch::Matchers::WithinAbs(7.0 - (0.31 * 1.67), 1e-4));
        CHECK_THAT(b.max.z, Catch::Matchers::WithinAbs(7.0 + (0.31 * 1.67), 1e-4));
    }
    SECTION("y offset moves the box up") {
        const Placement p = place(&asset, 0, 1.5F, -1);
        const Aabb b = game::placementAabb(p, 0.0F, 0.0F);
        CHECK_THAT(b.min.y, Catch::Matchers::WithinAbs(1.5 - 0.001, 1e-4));
        CHECK_THAT(b.max.y, Catch::Matchers::WithinAbs(1.5 + 0.605, 1e-4));
    }
    SECTION("chunkBaseY lifts the whole box, on top of the local y offset") {
        const Placement p = place(&asset, 0, 0.5F, -1);
        const Aabb b = game::placementAabb(p, 0.0F, 1.0F);
        CHECK_THAT(b.min.y, Catch::Matchers::WithinAbs(1.5 - 0.001, 1e-4));
        CHECK_THAT(b.max.y, Catch::Matchers::WithinAbs(1.5 + 0.605, 1e-4));
        // x and z do not move with the floor.
        CHECK(approx(game::placementAabb(p, 0.0F, -1.0F),
                     box(-0.3F, -0.5F - 0.001F, -1.31F, 0.3F, -0.5F + 0.605F, -0.69F)));
    }
    SECTION("the world z is chunkZEnd + local z for any slot") {
        for (const float zEnd : {12.0F, 0.0F, -36.0F, -4800.0F}) {
            const Placement p = place(&asset, 0, 0, -11);
            const Aabb b = game::placementAabb(p, zEnd, 0.0F);
            INFO("zEnd " << zEnd);
            CHECK_THAT(b.min.z,
                       Catch::Matchers::WithinAbs(static_cast<double>(zEnd) - 11.31, 2e-3));
            CHECK_THAT(b.max.z,
                       Catch::Matchers::WithinAbs(static_cast<double>(zEnd) - 10.69, 2e-3));
        }
    }
}

TEST_CASE("placementAabb rotates asymmetric bounds about Y and encloses them",
          "[game][collision]") {
    const KitAsset asset = cornerAsset(); // x in [0,2], y in [0,1], z in [0,1] before rotation

    SECTION("0 degrees: as modelled") {
        CHECK(
            approx(game::placementAabb(place(&asset, 0, 0, 0), 0.0F, 0.0F), box(0, 0, 0, 2, 1, 1)));
    }
    SECTION("+90 degrees: x' = z, z' = -x (right-handed, Y up)") {
        CHECK(approx(game::placementAabb(place(&asset, 0, 0, 0, 90.0F), 0.0F, 0.0F),
                     box(0, 0, -2, 1, 1, 0)));
    }
    SECTION("180 degrees: both horizontal axes flip") {
        CHECK(approx(game::placementAabb(place(&asset, 0, 0, 0, 180.0F), 0.0F, 0.0F),
                     box(-2, 0, -1, 0, 1, 0)));
    }
    SECTION("-90 degrees: x' = -z, z' = x") {
        CHECK(approx(game::placementAabb(place(&asset, 0, 0, 0, -90.0F), 0.0F, 0.0F),
                     box(-1, 0, 0, 0, 1, 2)));
    }
    SECTION("270 equals -90") {
        CHECK(approx(game::placementAabb(place(&asset, 0, 0, 0, 270.0F), 0.0F, 0.0F),
                     game::placementAabb(place(&asset, 0, 0, 0, -90.0F), 0.0F, 0.0F)));
    }
    SECTION("rotation happens before translation") {
        const Aabb b = game::placementAabb(place(&asset, 3, 0, -4, 90.0F), 0.0F, 0.0F);
        CHECK(approx(b, box(3, 0, -6, 4, 1, -4)));
    }
    SECTION("45 degrees: a conservative enclosing box, never smaller than the shape") {
        const Aabb b = game::placementAabb(place(&asset, 0, 0, 0, 45.0F), 0.0F, 0.0F);
        // The rotated 2 x 1 footprint spans sqrt(2) * 1.5 = 2.12 along the diagonal directions.
        CHECK(b.max.x - b.min.x > 2.0F);
        CHECK(b.max.z - b.min.z > 1.4F);
        CHECK(b.min.y == 0.0F);
        CHECK(b.max.y == 1.0F);
    }
    SECTION("a symmetric box is unchanged by 180 and swaps x/z extents at 90") {
        const KitAsset kitBox = boxAsset();
        const Aabb b0 = game::placementAabb(place(&kitBox, 0, 0, 0), 0.0F, 0.0F);
        const Aabb b180 = game::placementAabb(place(&kitBox, 0, 0, 0, 180.0F), 0.0F, 0.0F);
        const Aabb b90 = game::placementAabb(place(&kitBox, 0, 0, 0, 90.0F), 0.0F, 0.0F);
        CHECK(approx(b0, b180));
        CHECK_THAT(b90.max.x - b90.min.x, Catch::Matchers::WithinAbs(0.62, 1e-4));
        CHECK_THAT(b90.max.z - b90.min.z, Catch::Matchers::WithinAbs(0.6, 1e-4));
    }
}

// ------------------------------------------------------------------ player box
TEST_CASE("playerAabb is kSize around the player, shrunk by the skin", "[game][collision]") {
    STATIC_CHECK(game::kPlayerSkin > 0.0F);
    STATIC_CHECK(game::kPlayerSkin < 0.1F);

    Player player;
    CHECK(approx(game::playerAabb(player), expectedPlayerBox(0, 0, 0)));

    // Standing on the floor never overlaps the floor's top face (y = 0), skin or not.
    CHECK(game::playerAabb(player).min.y >= 0.0F);

    // Move into the right lane, mid-jump, some way down the track.
    player.update(kDt, Input{.right = true, .jump = true});
    for (int i = 0; i < 10; ++i) {
        player.update(kDt, Input{});
    }
    player.moveForward(37.5F);
    REQUIRE(player.x() > 0.0F);
    REQUIRE(player.y() > 0.0F);
    CHECK(approx(game::playerAabb(player), expectedPlayerBox(player.x(), player.y(), player.z())));
}

// ------------------------------------------------------------------ findHit scenarios
TEST_CASE("findHit: the PLAN.md scenarios", "[game][collision]") {
    const KitAsset kitBox = boxAsset();
    constexpr float kScale = 1.67F; // ~1 m cubes, as in the cube chunks
    const float cubeTop = 0.605F * kScale;

    // PlacedChunk covering [-12, 0): entry edge (zEnd) at 0. A cube in the middle lane 6 m in.
    ChunkPrefab data;
    data.name = "one_cube";
    data.tags = {"cube"};
    data.placements.push_back(place(&kitBox, 0, 0, -6, 0, kScale));
    const PlacedChunk chunk{.zStart = -12.0F, .prefab = &data};
    const std::array<const PlacedChunk*, 2> chunks{&chunk, nullptr}; // null = no next chunk

    const auto playerAt = [](float x, float y, float z) { return expectedPlayerBox(x, y, z); };

    SECTION("miss: another lane") {
        CHECK_FALSE(game::findHit(playerAt(2, 0, -6), chunks).has_value());
        CHECK_FALSE(game::findHit(playerAt(-2, 0, -6), chunks).has_value());
    }
    SECTION("miss: same lane, not there yet or already past") {
        CHECK_FALSE(game::findHit(playerAt(0, 0, -4), chunks).has_value());
        CHECK_FALSE(game::findHit(playerAt(0, 0, -8), chunks).has_value());
    }
    SECTION("lane hit") {
        const std::optional<Hit> found = game::findHit(playerAt(0, 0, -6), chunks);
        REQUIRE(found.has_value());
        const Hit hit = found.value_or(Hit{});
        CHECK(hit.chunk == &chunk);
        CHECK(hit.placement == data.placements.data());
        CHECK(approx(hit.box, game::placementAabb(data.placements[0], chunk.zEnd(), 0.0F)));
    }
    SECTION("hit while sliding between lanes: the player box is 0.5 m wide") {
        CHECK(game::findHit(playerAt(0.6F, 0, -6), chunks).has_value());
        CHECK_FALSE(game::findHit(playerAt(1.0F, 0, -6), chunks).has_value());
    }
    SECTION("jump-over clear: feet above the cube") {
        CHECK_FALSE(game::findHit(playerAt(0, cubeTop + 0.05F, -6), chunks).has_value());
        CHECK_FALSE(game::findHit(playerAt(0, 1.2F, -6), chunks).has_value());
    }
    SECTION("land-on-top: resting exactly on the top face is a graze, sinking in is a hit") {
        CHECK_FALSE(game::findHit(playerAt(0, cubeTop, -6), chunks).has_value());
        CHECK(game::findHit(playerAt(0, cubeTop - 0.1F, -6), chunks).has_value());
    }
    SECTION("hit in the next chunk") {
        ChunkPrefab nextData;
        nextData.name = "next";
        nextData.tags = {"cube"};
        nextData.placements.push_back(place(&kitBox, 0, 0, -1, 0, kScale)); // world z = -13
        const PlacedChunk next{.zStart = -24.0F, .prefab = &nextData};
        const std::array<const PlacedChunk*, 2> both{&chunk, &next};
        const std::optional<Hit> found = game::findHit(playerAt(0, 0, -12.9F), both);
        REQUIRE(found.has_value());
        CHECK(found.value_or(Hit{}).chunk == &next);
        // ...and not with only the current chunk in view.
        CHECK_FALSE(game::findHit(playerAt(0, 0, -12.9F), chunks).has_value());
    }
    SECTION("a raised chunk lifts its obstacles: findHit uses the slot's baseY") {
        const PlacedChunk raised{.zStart = -12.0F, .baseY = 2.0F, .prefab = &data};
        const std::array<const PlacedChunk*, 2> raisedChunks{&raised, nullptr};
        // The cube now spans y in [2, 2 + cubeTop]: a 1.7 m player on the old floor passes under
        // it...
        CHECK_FALSE(game::findHit(playerAt(0, 0, -6), raisedChunks).has_value());
        // ...a player standing on the raised floor hits it...
        const std::optional<Hit> found = game::findHit(playerAt(0, 2, -6), raisedChunks);
        REQUIRE(found.has_value());
        CHECK(approx(found.value_or(Hit{}).box,
                     game::placementAabb(data.placements[0], raised.zEnd(), 2.0F)));
        // ...and a jump clears it at the same height above the floor as before.
        CHECK_FALSE(game::findHit(playerAt(0, 2 + cubeTop + 0.05F, -6), raisedChunks).has_value());
    }
    SECTION("placements that cannot hit are skipped") {
        KitAsset tile = boxAsset();
        tile.name = "floor_tile_a";
        tile.collider = ColliderKind::None;
        KitAsset coin = boxAsset();
        coin.name = "coin";
        coin.collider = ColliderKind::Sphere;
        coin.radius = 0.3F;
        ChunkPrefab soft;
        soft.name = "soft";
        soft.tags = {"cube"};
        soft.placements.push_back(place(&tile, 0, 0, -6));
        soft.placements.push_back(place(&coin, 0, 0, -6));
        soft.placements.push_back(place(nullptr, 0, 0, -6)); // unresolved asset name
        const PlacedChunk softChunk{.zStart = -12.0F, .prefab = &soft};
        const std::array<const PlacedChunk*, 2> only{&softChunk, nullptr};
        CHECK_FALSE(game::findHit(playerAt(0, 0, -6), only).has_value());

        const PlacedChunk empty{.zStart = -12.0F, .prefab = nullptr};
        const std::array<const PlacedChunk*, 2> none{&empty, nullptr};
        CHECK_FALSE(game::findHit(playerAt(0, 0, -6), none).has_value());
    }
    SECTION("the first overlapping placement wins") {
        ChunkPrefab two;
        two.name = "two";
        two.tags = {"cube"};
        two.placements.push_back(place(&kitBox, 0, 0, -6, 0, kScale));
        two.placements.push_back(place(&kitBox, 0, 0, -6.2F, 0, kScale));
        const PlacedChunk twoChunk{.zStart = -12.0F, .prefab = &two};
        const std::array<const PlacedChunk*, 1> one{&twoChunk};
        const std::optional<Hit> found = game::findHit(playerAt(0, 0, -6), one);
        REQUIRE(found.has_value());
        CHECK(found.value_or(Hit{}).placement == two.placements.data());
    }
}

TEST_CASE("findHit does not allocate", "[game][collision]") {
    const KitAsset kitBox = boxAsset();
    ChunkPrefab data;
    data.name = "many";
    data.tags = {"cube"};
    for (int i = 0; i < 40; ++i) {
        data.placements.push_back(place(&kitBox, static_cast<float>((i % 3) - 1) * 2.0F, 0.0F,
                                        -0.25F - (static_cast<float>(i) * 0.28F), 0, 1.0F));
    }
    const PlacedChunk a{.zStart = -12.0F, .prefab = &data};
    const PlacedChunk b{.zStart = -24.0F, .prefab = &data};
    const std::array<const PlacedChunk*, 2> chunks{&a, &b};
    const Aabb player = expectedPlayerBox(2, 0, -1.0F); // whether it hits is irrelevant here

    const std::size_t before = g_allocations;
    int hits = 0;
    for (int i = 0; i < 1000; ++i) {
        hits += game::findHit(player, chunks).has_value() ? 1 : 0;
    }
    CHECK(g_allocations == before);
    CHECK(hits >= 0); // the loop must not be optimised away
}

// ------------------------------------------------------------------ Track::chunkAt
TEST_CASE("Track::chunkAt returns the slot containing z, or null", "[game][collision]") {
    const Track track; // slots at 0, -12, ..., -96 covering [-96, 12)
    REQUIRE(track.chunkAt(0.0F) != nullptr);
    CHECK(track.chunkAt(0.0F)->zStart == 0.0F);
    CHECK(track.chunkAt(11.99F)->zStart == 0.0F);
    CHECK(track.chunkAt(-0.01F)->zStart == -12.0F);
    CHECK(track.chunkAt(-12.0F)->zStart == -12.0F);
    CHECK(track.chunkAt(-12.0F - ChunkPrefab::kLength)->zStart == -24.0F);
    CHECK(track.chunkAt(track.frontZ())->zStart == track.frontZ());
    CHECK(track.chunkAt(12.0F) == nullptr);
    CHECK(track.chunkAt(track.frontZ() - 0.01F) == nullptr);

    // The pair collision uses: the player's chunk and the one in front of it.
    const float z = -5.0F;
    const PlacedChunk* current = track.chunkAt(z);
    const PlacedChunk* next = track.chunkAt(z - ChunkPrefab::kLength);
    REQUIRE(current != nullptr);
    REQUIRE(next != nullptr);
    CHECK(next->zStart == current->zStart - ChunkPrefab::kLength);
}
