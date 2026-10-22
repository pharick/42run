// M1.6: engine::Camera (view / projection from position, target, fovY) and engine::OrbitCamera
// (debug orbit on a sphere around the target). Pure math, no GL.

#include "engine/camera/camera.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <sstream>
#include <string>

using engine::Camera;
using engine::OrbitCamera;
using math::Mat4;
using math::Vec3;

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

constexpr float kTol = 1e-4F;

constexpr Vec3 v3(float x, float y, float z) noexcept {
    return {.x = x, .y = y, .z = z};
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

template <typename T>
class ApproxMatcher final : public Catch::Matchers::MatcherGenericBase {
public:
    explicit ApproxMatcher(T expected, float tol) : expected_(expected), tol_(tol) {}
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

} // namespace

// ------------------------------------------------------------------ Camera
TEST_CASE("Camera builds view and projection from its fields", "[engine][camera]") {
    Camera cam;
    cam.position = v3(0.0F, 3.0F, 4.0F);
    cam.target = v3(0.0F, 0.0F, 0.0F);
    cam.fovY = math::radians(60.0F);
    cam.zNear = 0.5F;
    cam.zFar = 50.0F;

    CHECK_THAT(cam.view(), IsApprox(math::lookAt(cam.position, cam.target, cam.up)));
    // The target sits straight ahead at the camera's distance (5 m here).
    CHECK_THAT(math::transformPoint(cam.view(), cam.target), IsApprox(v3(0.0F, 0.0F, -5.0F)));
    CHECK_THAT(math::transformPoint(cam.view(), cam.position), IsApprox(Vec3{}));

    const float aspect = 16.0F / 9.0F;
    CHECK_THAT(cam.projection(aspect),
               IsApprox(math::perspective(cam.fovY, aspect, cam.zNear, cam.zFar)));
    CHECK_THAT(cam.viewProjection(aspect), IsApprox(cam.projection(aspect) * cam.view()));

    // Aspect only scales x: a wider framebuffer must not stretch the image vertically.
    const Mat4 wide = cam.projection(2.0F);
    const Mat4 square = cam.projection(1.0F);
    CHECK_THAT(wide.at(0, 0) * 2.0F, IsApprox(square.at(0, 0)));
    CHECK_THAT(wide.at(1, 1), IsApprox(square.at(1, 1)));
    CHECK_THAT(wide.at(2, 2), IsApprox(square.at(2, 2)));
}

TEST_CASE("Camera defaults are a sane view of the lane area", "[engine][camera]") {
    const Camera cam;
    CHECK(cam.fovY > math::radians(30.0F));
    CHECK(cam.fovY < math::radians(90.0F));
    CHECK(cam.zNear > 0.0F);
    CHECK(cam.zFar > cam.zNear);
    CHECK(cam.up == v3(0.0F, 1.0F, 0.0F));
    // Looking forward along -Z from behind the origin.
    CHECK(math::transformPoint(cam.view(), cam.target).z < 0.0F);
}

// ------------------------------------------------------------------ OrbitCamera
TEST_CASE("OrbitCamera positions the camera on a sphere around the target", "[engine][camera]") {
    OrbitCamera orbit;
    orbit.target = v3(1.0F, 0.4F, -2.0F);
    orbit.distance = 5.0F;

    SECTION("yaw 0 / pitch 0 is behind the target on +Z, looking down the track") {
        orbit.yaw = 0.0F;
        orbit.pitch = 0.0F;
        CHECK_THAT(orbit.position(), IsApprox(orbit.target + v3(0.0F, 0.0F, 5.0F)));
    }
    SECTION("yaw +90 degrees moves to +X, like rotateY(+90) takes +Z to +X") {
        orbit.yaw = math::radians(90.0F);
        orbit.pitch = 0.0F;
        CHECK_THAT(orbit.position(), IsApprox(orbit.target + v3(5.0F, 0.0F, 0.0F)));
    }
    SECTION("positive pitch lifts the camera above the target") {
        orbit.yaw = 0.0F;
        orbit.pitch = math::radians(30.0F);
        const Vec3 p = orbit.position();
        CHECK_THAT(p.y - orbit.target.y, IsApprox(5.0F * std::sin(math::radians(30.0F))));
        CHECK_THAT(p.z - orbit.target.z, IsApprox(5.0F * std::cos(math::radians(30.0F))));
        CHECK_THAT(p.x, IsApprox(orbit.target.x));
    }
    SECTION("the position stays at `distance` from the target for any angles") {
        for (const float yaw : {-2.0F, 0.3F, 1.7F, 4.0F}) {
            for (const float pitch : {-1.2F, 0.0F, 0.9F}) {
                orbit.yaw = yaw;
                orbit.pitch = pitch;
                INFO("yaw " << yaw << " pitch " << pitch);
                CHECK_THAT(math::length(orbit.position() - orbit.target), IsApprox(5.0F));
            }
        }
    }
}

TEST_CASE("OrbitCamera::rotate accumulates and clamps the pitch", "[engine][camera]") {
    OrbitCamera orbit;
    orbit.yaw = 0.0F;
    orbit.pitch = 0.0F;

    orbit.rotate(0.25F, 0.5F);
    CHECK_THAT(orbit.yaw, IsApprox(0.25F));
    CHECK_THAT(orbit.pitch, IsApprox(0.5F));
    orbit.rotate(0.25F, -0.5F);
    CHECK_THAT(orbit.yaw, IsApprox(0.5F));
    CHECK_THAT(orbit.pitch, IsApprox(0.0F));

    // Never reaches the pole: lookAt's up vector must stay independent of the view direction.
    orbit.rotate(0.0F, math::radians(500.0F));
    CHECK(orbit.pitch < math::radians(90.0F));
    CHECK(orbit.pitch >= math::radians(85.0F));
    const Vec3 top = orbit.position();
    CHECK(top.y - orbit.target.y < orbit.distance); // not exactly overhead

    orbit.rotate(0.0F, math::radians(-500.0F));
    CHECK(orbit.pitch > math::radians(-90.0F));
    CHECK(orbit.pitch <= math::radians(-85.0F));

    // Yaw is unbounded in either direction.
    orbit.rotate(math::radians(720.0F), 0.0F);
    CHECK(orbit.yaw > math::radians(700.0F));
}

TEST_CASE("OrbitCamera::zoom scales the distance within its limits", "[engine][camera]") {
    OrbitCamera orbit;
    orbit.distance = 4.0F;
    orbit.minDistance = 1.0F;
    orbit.maxDistance = 10.0F;

    orbit.zoom(0.5F);
    CHECK_THAT(orbit.distance, IsApprox(2.0F));
    orbit.zoom(2.0F);
    CHECK_THAT(orbit.distance, IsApprox(4.0F));

    orbit.zoom(1e-6F);
    CHECK_THAT(orbit.distance, IsApprox(1.0F)); // clamped at minDistance
    orbit.zoom(1e6F);
    CHECK_THAT(orbit.distance, IsApprox(10.0F)); // clamped at maxDistance
    orbit.zoom(1.0F);
    CHECK_THAT(orbit.distance, IsApprox(10.0F));
}

TEST_CASE("OrbitCamera::camera always looks at the target", "[engine][camera]") {
    OrbitCamera orbit;
    orbit.target = v3(-2.0F, 1.0F, -12.0F); // a lane position down the track
    orbit.distance = 6.0F;

    for (const float yaw : {0.0F, 1.0F, 2.5F, -0.7F}) {
        for (const float pitch : {-0.4F, 0.2F, 1.1F}) {
            orbit.yaw = yaw;
            orbit.pitch = pitch;
            const Camera cam = orbit.camera();
            INFO("yaw " << yaw << " pitch " << pitch);
            CHECK(cam.target == orbit.target);
            CHECK_THAT(cam.position, IsApprox(orbit.position()));
            CHECK(cam.up == v3(0.0F, 1.0F, 0.0F));
            // In view space the target is dead centre, `distance` ahead.
            CHECK_THAT(math::transformPoint(cam.view(), orbit.target),
                       IsApprox(v3(0.0F, 0.0F, -6.0F)));
        }
    }

    // The camera's lens settings come from Camera's defaults, not from the orbit.
    const Camera defaults;
    const Camera fromOrbit = orbit.camera();
    CHECK(fromOrbit.fovY == defaults.fovY);
    CHECK(fromOrbit.zNear == defaults.zNear);
    CHECK(fromOrbit.zFar == defaults.zFar);
}
