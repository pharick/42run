// M1.2: vec.hpp / mat4.hpp / transform.hpp. Conventions under test (assets/README.md):
// right-handed, Y up, camera looks down -Z, column-major storage, column vectors (A * B applies
// B first), kit rotations RX/RY/RZ from tools/kitgen.py, composition T @ RY @ RX.

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <sstream>
#include <string>

using math::Mat4;
using math::Vec3;
using math::Vec4;

// Readable failure output: Catch prints "{?}" for types without operator<<.
namespace Catch {
template <>
struct StringMaker<Vec3> {
    static std::string convert(const Vec3& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ", " << v.z << ")";
        return out.str();
    }
};
template <>
struct StringMaker<Mat4> {
    static std::string convert(const Mat4& m) {
        std::ostringstream out;
        for (int r = 0; r < 4; ++r) {
            out << "\n  [";
            for (int c = 0; c < 4; ++c) {
                out << (c > 0 ? ", " : "") << m.at(r, c);
            }
            out << "]";
        }
        return out.str();
    }
};
} // namespace Catch

namespace {

constexpr float kTol = 1e-5F;

constexpr Vec3 v3(float x, float y, float z) noexcept {
    return Vec3(x, y, z);
}

bool approxEq(float a, float b, float tol) {
    return std::fabs(a - b) <= tol;
}

bool approxEq(Vec3 a, Vec3 b, float tol) {
    return approxEq(a.x, b.x, tol) && approxEq(a.y, b.y, tol) && approxEq(a.z, b.z, tol);
}

bool approxEq(const Mat4& a, const Mat4& b, float tol) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!approxEq(a.at(r, c), b.at(r, c), tol)) {
                return false;
            }
        }
    }
    return true;
}

// CHECK_THAT(actual, IsApprox(expected)) prints both sides on failure.
template <typename T>
class ApproxMatcher final : public Catch::Matchers::MatcherGenericBase {
public:
    explicit ApproxMatcher(T expected, float tol) : expected_{expected}, tol_{tol} {}

    [[nodiscard]] bool match(const T& actual) const { return approxEq(actual, expected_, tol_); }

    [[nodiscard]] std::string describe() const override {
        return "is approximately " + Catch::StringMaker<T>::convert(expected_);
    }

private:
    T expected_;
    float tol_;
};

template <typename T>
ApproxMatcher<T> IsApprox(T expected, float tol = kTol) {
    return ApproxMatcher<T>(expected, tol);
}

// Clip-space -> NDC for a projection matrix (the divide the GPU does).
Vec3 project(const Mat4& p, Vec3 point) {
    const Vec4 clip = p * Vec4(point.x, point.y, point.z, 1.0F);
    return v3(clip.x / clip.w, clip.y / clip.w, clip.z / clip.w);
}

const Vec3 kX = v3(1.0F, 0.0F, 0.0F);
const Vec3 kY = v3(0.0F, 1.0F, 0.0F);
const Vec3 kZ = v3(0.0F, 0.0F, 1.0F);

} // namespace

// ------------------------------------------------------------------ compile-time guarantees
// These fail to compile, not to run: the constexpr parts of the API really are constexpr.
static_assert(math::dot(v3(1.0F, 2.0F, 3.0F), v3(4.0F, 5.0F, 6.0F)) == 32.0F);
static_assert(math::cross(v3(1.0F, 0.0F, 0.0F), v3(0.0F, 1.0F, 0.0F)) == v3(0.0F, 0.0F, 1.0F));
static_assert(math::lengthSquared(v3(3.0F, 0.0F, 4.0F)) == 25.0F);
static_assert(Mat4::identity() * Mat4::identity() == Mat4::identity());
static_assert(math::transpose(math::transpose(math::translate(v3(1.0F, 2.0F, 3.0F)))) ==
              math::translate(v3(1.0F, 2.0F, 3.0F)));
static_assert(math::transformPoint(math::translate(v3(1.0F, 2.0F, 3.0F)), Vec3{}) ==
              v3(1.0F, 2.0F, 3.0F));
static_assert(math::radians(180.0F) == math::kPi);

// ------------------------------------------------------------------ Vec3
TEST_CASE("Vec3 arithmetic", "[math][vec]") {
    const Vec3 a = v3(1.0F, 2.0F, 3.0F);
    const Vec3 b = v3(-4.0F, 0.5F, 2.0F);

    CHECK(a + b == v3(-3.0F, 2.5F, 5.0F));
    CHECK(a - b == v3(5.0F, 1.5F, 1.0F));
    CHECK(-a == v3(-1.0F, -2.0F, -3.0F));
    CHECK(a * 2.0F == v3(2.0F, 4.0F, 6.0F));
    CHECK(2.0F * a == a * 2.0F);

    Vec3 c = a;
    c += b;
    CHECK(c == a + b);
    c -= b;
    CHECK(c == a);
    c *= 0.5F;
    CHECK(c == v3(0.5F, 1.0F, 1.5F));

    CHECK(Vec3{} == v3(0.0F, 0.0F, 0.0F)); // default is the zero vector
}

TEST_CASE("Vec3 lerp blends from a to b", "[math][vec]") {
    const Vec3 a = v3(1.0F, -2.0F, 4.0F);
    const Vec3 b = v3(3.0F, 2.0F, -4.0F);

    CHECK(math::lerp(a, b, 0.0F) == a);
    CHECK(math::lerp(a, b, 1.0F) == b);
    CHECK(math::lerp(a, b, 0.5F) == v3(2.0F, 0.0F, 0.0F));
    CHECK(math::lerp(a, b, 0.25F) == v3(1.5F, -1.0F, 2.0F));
    CHECK(math::lerp(a, a, 0.7F) == a);                      // nothing to blend: exactly a
    CHECK(math::lerp(a, b, 2.0F) == v3(5.0F, 6.0F, -12.0F)); // not clamped

    static_assert(math::lerp(Vec3(0.0F, 0.0F, 0.0F), Vec3(2.0F, 4.0F, 8.0F), 0.5F).z == 4.0F);
}

TEST_CASE("Vec3 dot, cross, length, normalize", "[math][vec]") {
    CHECK(math::dot(kX, kY) == 0.0F);
    CHECK(math::dot(kX, kX) == 1.0F);

    // Right-handed: x × y = z, y × z = x, z × x = y; anti-commutative.
    CHECK(math::cross(kX, kY) == kZ);
    CHECK(math::cross(kY, kZ) == kX);
    CHECK(math::cross(kZ, kX) == kY);
    CHECK(math::cross(kY, kX) == -kZ);
    CHECK(math::cross(kX, kX) == Vec3{});

    CHECK(math::length(v3(3.0F, 4.0F, 0.0F)) == 5.0F);
    CHECK(math::lengthSquared(v3(3.0F, 4.0F, 0.0F)) == 25.0F);

    const Vec3 n = math::normalize(v3(3.0F, 0.0F, 4.0F));
    CHECK_THAT(n, IsApprox(v3(0.6F, 0.0F, 0.8F)));
    CHECK_THAT(math::length(n), IsApprox(1.0F));
    CHECK(math::normalize(kY * 1000.0F) == kY);

    SECTION("degenerate input does not produce NaN") {
        CHECK(math::normalize(Vec3{}) == Vec3{});
        const Vec3 tiny = math::normalize(v3(1e-9F, 0.0F, 0.0F));
        CHECK(tiny == Vec3{});
        CHECK_FALSE(std::isnan(tiny.x));
    }
}

// ------------------------------------------------------------------ Mat4 basics
TEST_CASE("Mat4 storage is column-major", "[math][mat4]") {
    // This is what glUniformMatrix4fv(..., GL_FALSE, m.data()) relies on: translation in
    // elements 12..14, i.e. column 3, and at(row, col) == m[col * 4 + row].
    const Mat4 t = math::translate(v3(1.0F, 2.0F, 3.0F));
    CHECK(t.m[12] == 1.0F);
    CHECK(t.m[13] == 2.0F);
    CHECK(t.m[14] == 3.0F);
    CHECK(t.m[15] == 1.0F);
    CHECK(t.at(0, 3) == 1.0F);
    CHECK(t.at(3, 0) == 0.0F);
    CHECK(t.data() == t.m.data());

    const Mat4 id = Mat4::identity();
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            CHECK(id.at(r, c) == (r == c ? 1.0F : 0.0F));
        }
    }
    CHECK(Mat4{}.m[0] == 0.0F); // default is the zero matrix, not identity

    // Kit RY row 0 is [c, 0, s]: s lands in at(0, 2) == m[8], -s in at(2, 0) == m[2].
    const Mat4 ry = math::rotateY(math::radians(90.0F));
    CHECK_THAT(ry.m[8], IsApprox(1.0F));
    CHECK_THAT(ry.m[2], IsApprox(-1.0F));
}

TEST_CASE("Mat4 multiply, transpose, point/direction transform", "[math][mat4]") {
    const Mat4 t = math::translate(v3(10.0F, 0.0F, 0.0F));
    const Mat4 s = math::scale(v3(2.0F, 2.0F, 2.0F));
    const Vec3 p = v3(1.0F, 1.0F, 1.0F);

    // Column vectors: (t * s) * p scales first, then translates.
    CHECK(math::transformPoint(t * s, p) == v3(12.0F, 2.0F, 2.0F));
    CHECK(math::transformPoint(s * t, p) == v3(22.0F, 2.0F, 2.0F));
    CHECK(math::transformPoint(t * s, p) == math::transformPoint(t, math::transformPoint(s, p)));

    CHECK(t * Mat4::identity() == t);
    CHECK(Mat4::identity() * t == t);

    // Directions ignore translation, points do not.
    CHECK(math::transformDirection(t, kX) == kX);
    CHECK(math::transformDirection(t * s, kX) == v3(2.0F, 0.0F, 0.0F));
    CHECK(math::transformPoint(t, Vec3{}) == v3(10.0F, 0.0F, 0.0F));

    // Mat4 * Vec4 keeps w.
    const Vec4 r = t * Vec4(0.0F, 0.0F, 0.0F, 1.0F);
    CHECK(r == Vec4(10.0F, 0.0F, 0.0F, 1.0F));

    const Mat4 tt = math::transpose(t);
    CHECK(tt.at(3, 0) == 10.0F);
    CHECK(tt.at(0, 3) == 0.0F);
    CHECK(math::transpose(tt) == t);
}

TEST_CASE("Mat4 inverse", "[math][mat4]") {
    SECTION("closed forms") {
        const Vec3 d = v3(1.5F, -2.0F, 7.0F);
        REQUIRE(math::inverse(math::translate(d)).has_value());
        CHECK_THAT(math::inverse(math::translate(d)).value_or(Mat4{}),
                   IsApprox(math::translate(-d)));
        CHECK_THAT(math::inverse(math::scale(v3(2.0F, 4.0F, 8.0F))).value_or(Mat4{}),
                   IsApprox(math::scale(v3(0.5F, 0.25F, 0.125F))));
        CHECK_THAT(math::inverse(Mat4::identity()).value_or(Mat4{}), IsApprox(Mat4::identity()));
        // A rotation's inverse is its transpose.
        const Mat4 rot = math::rotateY(0.7F) * math::rotateX(-0.3F);
        CHECK_THAT(math::inverse(rot).value_or(Mat4{}), IsApprox(math::transpose(rot)));
    }

    SECTION("M * inverse(M) ~ I for a full model matrix") {
        const Mat4 m = math::translate(v3(3.0F, -1.0F, -24.0F)) *
                       math::rotateY(math::radians(35.0F)) * math::rotateX(math::radians(-20.0F)) *
                       math::scale(v3(2.0F, 0.5F, 1.5F));
        const auto inv = math::inverse(m);
        REQUIRE(inv.has_value());
        CHECK_THAT(m * inv.value_or(Mat4{}), IsApprox(Mat4::identity()));
        CHECK_THAT(inv.value_or(Mat4{}) * m, IsApprox(Mat4::identity()));
    }

    SECTION("singular matrices are reported, not inverted") {
        CHECK_FALSE(math::inverse(Mat4{}).has_value());
        CHECK_FALSE(math::inverse(math::scale(v3(1.0F, 0.0F, 1.0F))).has_value());
        Mat4 rank1{};
        rank1.at(3, 3) = 1.0F;
        CHECK_FALSE(math::inverse(rank1).has_value());
    }
}

// ------------------------------------------------------------------ transforms
TEST_CASE("rotations follow the kit's right-handed convention", "[math][transform]") {
    const float q = math::radians(90.0F);

    // kitgen.py: RY(+90) takes +Z to +X, RX(+90) takes +Y to +Z, RZ(+90) takes +X to +Y.
    CHECK_THAT(math::transformDirection(math::rotateY(q), kZ), IsApprox(kX));
    CHECK_THAT(math::transformDirection(math::rotateX(q), kY), IsApprox(kZ));
    CHECK_THAT(math::transformDirection(math::rotateZ(q), kX), IsApprox(kY));

    // Each axis is fixed by its own rotation.
    CHECK_THAT(math::transformDirection(math::rotateX(0.37F), kX), IsApprox(kX));
    CHECK_THAT(math::transformDirection(math::rotateY(0.37F), kY), IsApprox(kY));
    CHECK_THAT(math::transformDirection(math::rotateZ(0.37F), kZ), IsApprox(kZ));

    // Facing convention: props face +Z, the runner faces -Z, so the game applies RY(180).
    CHECK_THAT(math::transformDirection(math::rotateY(math::radians(180.0F)), kZ), IsApprox(-kZ));

    // Entry-for-entry against kitgen.py's RX/RY/RZ at an arbitrary angle.
    const float a = math::radians(35.0F);
    const float c = std::cos(a);
    const float s = std::sin(a);
    const Mat4 rx = math::rotateX(a);
    CHECK(rx.at(1, 1) == c);
    CHECK(rx.at(1, 2) == -s);
    CHECK(rx.at(2, 1) == s);
    CHECK(rx.at(2, 2) == c);
    const Mat4 ry = math::rotateY(a);
    CHECK(ry.at(0, 0) == c);
    CHECK(ry.at(0, 2) == s);
    CHECK(ry.at(2, 0) == -s);
    CHECK(ry.at(2, 2) == c);
    const Mat4 rz = math::rotateZ(a);
    CHECK(rz.at(0, 0) == c);
    CHECK(rz.at(0, 1) == -s);
    CHECK(rz.at(1, 0) == s);
    CHECK(rz.at(1, 1) == c);

    // Rotations preserve length and are undone by the opposite angle.
    const Vec3 v = v3(1.0F, 2.0F, 3.0F);
    CHECK_THAT(math::length(math::transformDirection(ry, v)), IsApprox(math::length(v)));
    CHECK_THAT(math::rotateX(a) * math::rotateX(-a), IsApprox(Mat4::identity()));
}

TEST_CASE("composition order matches the kit's T @ RY @ RX", "[math][transform]") {
    const Vec3 t = v3(5.0F, 1.0F, -12.0F);
    const float q = math::radians(90.0F);
    const Mat4 m = math::translate(t) * math::rotateY(q) * math::rotateX(q);

    // Hand-computed: RX(90) takes +Y to +Z, then RY(90) takes +Z to +X, then translate.
    // The reversed order (RX after RY) would give t + (0, 0, 1) instead.
    CHECK_THAT(math::transformPoint(m, kY), IsApprox(t + kX));

    // Step by step equals the product, for a generic point and angles.
    const Mat4 g = math::translate(t) * math::rotateY(0.4F) * math::rotateX(-1.1F);
    const Vec3 p = v3(0.3F, -0.8F, 1.7F);
    const Vec3 stepwise = math::transformPoint(
        math::translate(t),
        math::transformPoint(math::rotateY(0.4F), math::transformPoint(math::rotateX(-1.1F), p)));
    CHECK_THAT(math::transformPoint(g, p), IsApprox(stepwise));

    // Character rig: root @ T(joint) @ RX(stride) keeps the joint itself in place.
    const Vec3 shoulder = v3(0.25F, 1.35F, 0.0F);
    const Mat4 arm = math::translate(shoulder) * math::rotateX(math::radians(35.0F));
    CHECK_THAT(math::transformPoint(arm, Vec3{}), IsApprox(shoulder));
}

TEST_CASE("perspective maps the OpenGL depth range", "[math][transform]") {
    const float zNear = 0.1F;
    const float zFar = 100.0F;
    const float fovY = math::radians(60.0F);
    const float aspect = 16.0F / 9.0F;
    const Mat4 p = math::perspective(fovY, aspect, zNear, zFar);

    // z_eye = -near -> NDC -1, z_eye = -far -> NDC +1.
    CHECK_THAT(project(p, v3(0.0F, 0.0F, -zNear)).z, IsApprox(-1.0F));
    CHECK_THAT(project(p, v3(0.0F, 0.0F, -zFar)).z, IsApprox(1.0F));

    // w receives -z_eye, the on-axis point stays on axis.
    const Vec4 clip = p * Vec4(0.0F, 0.0F, -3.0F, 1.0F);
    CHECK_THAT(clip.w, IsApprox(3.0F));
    CHECK(clip.x == 0.0F);
    CHECK(clip.y == 0.0F);

    // The frustum edges land on NDC +-1: at distance d the half-height is d * tan(fovY / 2).
    const float d = 10.0F;
    const float halfH = d * std::tan(fovY * 0.5F);
    CHECK_THAT(project(p, v3(0.0F, halfH, -d)).y, IsApprox(1.0F));
    CHECK_THAT(project(p, v3(0.0F, -halfH, -d)).y, IsApprox(-1.0F));
    CHECK_THAT(project(p, v3(halfH * aspect, 0.0F, -d)).x, IsApprox(1.0F));

    // Depth is nonlinear: the midpoint in eye space is far past NDC 0.
    CHECK(project(p, v3(0.0F, 0.0F, -(zNear + zFar) * 0.5F)).z > 0.9F);

    CHECK(p.at(3, 2) == -1.0F);
    CHECK(p.at(3, 3) == 0.0F);
}

TEST_CASE("orthographic maps the box corners to the NDC cube", "[math][transform]") {
    const Mat4 o = math::orthographic(-4.0F, 6.0F, -1.0F, 3.0F, 0.5F, 20.5F);
    CHECK_THAT(project(o, v3(-4.0F, -1.0F, -0.5F)), IsApprox(v3(-1.0F, -1.0F, -1.0F)));
    CHECK_THAT(project(o, v3(6.0F, 3.0F, -20.5F)), IsApprox(v3(1.0F, 1.0F, 1.0F)));
    CHECK_THAT(project(o, v3(1.0F, 1.0F, -10.5F)), IsApprox(Vec3{}));
    CHECK(o.at(3, 3) == 1.0F); // no perspective divide
    CHECK(o.at(3, 2) == 0.0F);
}

TEST_CASE("lookAt builds a right-handed view looking down -Z", "[math][transform]") {
    SECTION("axis-aligned camera at (0, 0, 5)") {
        const Mat4 view = math::lookAt(v3(0.0F, 0.0F, 5.0F), Vec3{}, kY);
        CHECK_THAT(math::transformPoint(view, Vec3{}), IsApprox(v3(0.0F, 0.0F, -5.0F)));
        CHECK_THAT(math::transformPoint(view, v3(0.0F, 0.0F, 5.0F)), IsApprox(Vec3{}));
        CHECK_THAT(math::transformDirection(view, kX), IsApprox(kX)); // right stays right
        CHECK_THAT(math::transformDirection(view, kY), IsApprox(kY)); // up stays up
    }

    SECTION("tilted camera at (0, 3, 4): catches a transposed rotation") {
        const Vec3 eye = v3(0.0F, 3.0F, 4.0F);
        const Mat4 view = math::lookAt(eye, Vec3{}, kY);
        // The eye goes to the origin, the target sits 5 m straight ahead (-Z).
        CHECK_THAT(math::transformPoint(view, eye), IsApprox(Vec3{}));
        CHECK_THAT(math::transformPoint(view, Vec3{}), IsApprox(v3(0.0F, 0.0F, -5.0F)));
        // World +X is still camera +X; world up has a positive camera-y component.
        CHECK_THAT(math::transformDirection(view, kX), IsApprox(kX));
        CHECK(math::transformDirection(view, kY).y > 0.0F);
        // Rigid transform: inverse exists and undoes it.
        const auto inv = math::inverse(view);
        REQUIRE(inv.has_value());
        CHECK_THAT(view * inv.value_or(Mat4{}), IsApprox(Mat4::identity()));
        CHECK_THAT(math::transformPoint(inv.value_or(Mat4{}), Vec3{}), IsApprox(eye));
    }

    SECTION("the runner's camera: behind and above, looking down the track") {
        const Vec3 eye = v3(0.0F, 2.5F, 6.0F);
        const Vec3 target = v3(0.0F, 1.0F, -4.0F);
        const Mat4 view = math::lookAt(eye, target, kY);
        CHECK_THAT(math::transformPoint(view, target),
                   IsApprox(v3(0.0F, 0.0F, -math::length(target - eye))));
        // Lane x = +2 is to the camera's right.
        CHECK(math::transformPoint(view, v3(2.0F, 0.0F, -12.0F)).x > 0.0F);
    }
}

// ------------------------------------------------------------------ wrapTau
TEST_CASE("wrapTau folds any angle into [0, kTau)", "[math][transform]") {
    STATIC_CHECK(math::kTau == 2.0F * math::kPi);
    const float tau = math::kTau;

    SECTION("inside the range it is the identity") {
        CHECK(math::wrapTau(0.0F) == 0.0F);
        CHECK(math::wrapTau(1.0F) == 1.0F);
        CHECK(math::wrapTau(math::kPi) == math::kPi);
        CHECK(math::wrapTau(6.0F) == 6.0F);
    }
    SECTION("a full turn, or several, is zero; the rest is kept") {
        CHECK(math::wrapTau(tau) == 0.0F);
        CHECK(math::wrapTau(2.0F * tau) == 0.0F);
        CHECK_THAT(math::wrapTau(tau + 1.0F), Catch::Matchers::WithinAbs(1.0, 1e-5));
        CHECK_THAT(math::wrapTau((3.0F * tau) + 2.5F), Catch::Matchers::WithinAbs(2.5, 1e-5));
    }
    SECTION("a negative angle comes back from the top: the rigs step backwards too") {
        CHECK_THAT(math::wrapTau(-1.0F),
                   Catch::Matchers::WithinAbs(static_cast<double>(tau) - 1.0, 1e-5));
        CHECK_THAT(math::wrapTau(-tau - 0.5F),
                   Catch::Matchers::WithinAbs(static_cast<double>(tau) - 0.5, 1e-5));
        CHECK(math::wrapTau(-tau) == 0.0F);
    }
    SECTION("the result is never kTau itself, even for a hair below zero") {
        // fmod leaves a tiny negative as it is; adding a turn to it rounds to kTau in float.
        for (const float hair : {-1e-9F, -1e-7F, -1e-5F}) {
            INFO(hair);
            const float wrapped = math::wrapTau(hair);
            CHECK(wrapped >= 0.0F);
            CHECK(wrapped < tau);
        }
    }
    SECTION("a long run of small steps stays in range") {
        float phase = 0.0F;
        for (int i = 0; i < 100000; ++i) {
            phase = math::wrapTau(phase + 0.37F);
            if (phase < 0.0F || phase >= tau) {
                FAIL("step " << i << " left the range: " << phase);
            }
        }
    }
}
