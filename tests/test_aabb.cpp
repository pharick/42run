// M2.6: game::Aabb, the box every hit test runs on. Pure math: the strict box-box overlap and the
// box-sphere test the pickups use. No GL, no files.

#include "engine/math/vec.hpp"
#include "game/world/aabb.hpp"

#include <catch2/catch_amalgamated.hpp>

using game::Aabb;

namespace {

Aabb box(float x0, float y0, float z0, float x1, float y1, float z1) {
    return Aabb{.min = math::Vec3(x0, y0, z0), .max = math::Vec3(x1, y1, z1)};
}

} // namespace

TEST_CASE("Aabb::overlaps is strict on every axis", "[game][aabb]") {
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

TEST_CASE("Aabb::overlapsSphere uses the closest point of the box", "[game][aabb]") {
    const Aabb a = box(0, 0, 0, 1, 1, 1);

    SECTION("a centre inside the box always overlaps") {
        CHECK(a.overlapsSphere(math::Vec3(0.5F, 0.5F, 0.5F), 0.1F));
        CHECK(a.overlapsSphere(math::Vec3(0.5F, 0.5F, 0.5F), 5.0F)); // swallows the box
    }
    SECTION("off a face the distance is along that axis") {
        CHECK(a.overlapsSphere(math::Vec3(1.2F, 0.5F, 0.5F), 0.3F));
        CHECK_FALSE(a.overlapsSphere(math::Vec3(1.4F, 0.5F, 0.5F), 0.3F));
        CHECK(a.overlapsSphere(math::Vec3(0.5F, -0.2F, 0.5F), 0.3F));
        CHECK_FALSE(a.overlapsSphere(math::Vec3(0.5F, 0.5F, -0.4F), 0.3F));
    }
    SECTION("off a corner the closest point is the corner: sqrt(3 * 0.2^2) = 0.346") {
        CHECK(a.overlapsSphere(math::Vec3(1.2F, 1.2F, 1.2F), 0.35F));
        CHECK_FALSE(a.overlapsSphere(math::Vec3(1.2F, 1.2F, 1.2F), 0.34F));
    }
    SECTION("strict: a sphere that only touches a face does not overlap") {
        CHECK_FALSE(a.overlapsSphere(math::Vec3(1.5F, 0.5F, 0.5F), 0.5F));
        CHECK_FALSE(a.overlapsSphere(math::Vec3(0.5F, 2.0F, 0.5F), 1.0F));
    }
    SECTION("a zero radius never overlaps, not even inside") {
        CHECK_FALSE(a.overlapsSphere(math::Vec3(0.5F, 0.5F, 0.5F), 0.0F));
    }
}
