#pragma once

#include "engine/math/constants.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace math {

[[nodiscard]] constexpr float radians(float degrees) noexcept {
    return degrees * (kPi / 180.0F);
}

/** The S-curve 3t^2 - 2t^3 over [0, 1], clamped outside it: flat at both ends. */
[[nodiscard]] constexpr float smoothstep(float t) noexcept {
    const float x = std::clamp(t, 0.0F, 1.0F);
    return (3.0F - (2.0F * x)) * x * x;
}

/** `angle` wrapped into [0, kTau), radians. */
[[nodiscard]] inline float wrapTau(float angle) noexcept {
    angle = std::fmod(angle, kTau);
    if (angle < 0.0F) {
        angle += kTau;
    }
    if (angle >= kTau) {
        angle = 0.0F; // a hair below zero rounds up to a full turn
    }
    return angle;
}

[[nodiscard]] constexpr Mat4 translate(Vec3 t) noexcept {
    Mat4 result = Mat4::identity();
    result.at(0, 3) = t.x;
    result.at(1, 3) = t.y;
    result.at(2, 3) = t.z;
    return result;
}

[[nodiscard]] constexpr Mat4 scale(Vec3 s) noexcept {
    Mat4 result = Mat4::identity();
    result.at(0, 0) = s.x;
    result.at(1, 1) = s.y;
    result.at(2, 2) = s.z;
    return result;
}

/** Rotation about the x axis, right-handed. */
[[nodiscard]] inline Mat4 rotateX(float angleRadians) noexcept {
    const float c = std::cos(angleRadians);
    const float s = std::sin(angleRadians);
    Mat4 result = Mat4::identity();
    result.at(1, 1) = c;
    result.at(1, 2) = -s;
    result.at(2, 1) = s;
    result.at(2, 2) = c;
    return result;
}

/** Rotation about the y axis, right-handed. */
[[nodiscard]] inline Mat4 rotateY(float angleRadians) noexcept {
    const float c = std::cos(angleRadians);
    const float s = std::sin(angleRadians);
    Mat4 result = Mat4::identity();
    result.at(0, 0) = c;
    result.at(0, 2) = s;
    result.at(2, 0) = -s;
    result.at(2, 2) = c;
    return result;
}

/** Rotation about the z axis, right-handed. */
[[nodiscard]] inline Mat4 rotateZ(float angleRadians) noexcept {
    const float c = std::cos(angleRadians);
    const float s = std::sin(angleRadians);
    Mat4 result = Mat4::identity();
    result.at(0, 0) = c;
    result.at(0, 1) = -s;
    result.at(1, 0) = s;
    result.at(1, 1) = c;
    return result;
}

/**
 * Perspective projection with OpenGL clip conventions: z_eye = -zNear -> -1, z_eye = -zFar -> +1.
 * Requires zNear > 0, zFar > zNear, aspect > 0.
 */
[[nodiscard]] inline Mat4 perspective(float fovYRadians, float aspect, float zNear,
                                      float zFar) noexcept {
    const float f = 1.0F / std::tan(fovYRadians * 0.5F);
    Mat4 result{};
    result.at(0, 0) = f / aspect;
    result.at(1, 1) = f;
    result.at(2, 2) = (zFar + zNear) / (zNear - zFar);
    result.at(2, 3) = (2.0F * zFar * zNear) / (zNear - zFar);
    result.at(3, 2) = -1.0F;
    return result;
}

/** Orthographic projection with OpenGL clip conventions; the box maps to [-1, 1]^3. */
[[nodiscard]] constexpr Mat4 orthographic(float left, float right, float bottom, float top,
                                          float zNear, float zFar) noexcept {
    Mat4 result{};
    result.at(0, 0) = 2.0F / (right - left);
    result.at(1, 1) = 2.0F / (top - bottom);
    result.at(2, 2) = -2.0F / (zFar - zNear);
    result.at(0, 3) = -(right + left) / (right - left);
    result.at(1, 3) = -(top + bottom) / (top - bottom);
    result.at(2, 3) = -(zFar + zNear) / (zFar - zNear);
    result.at(3, 3) = 1.0F;
    return result;
}

/**
 * The view matrix looking from `eye` at `target`; `up` must not be parallel to the line of sight.
 */
[[nodiscard]] inline Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) noexcept {
    const Vec3 f = normalize(target - eye);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);

    Mat4 result = Mat4::identity();
    result.at(0, 0) = s.x;
    result.at(0, 1) = s.y;
    result.at(0, 2) = s.z;
    result.at(1, 0) = u.x;
    result.at(1, 1) = u.y;
    result.at(1, 2) = u.z;
    result.at(2, 0) = -f.x;
    result.at(2, 1) = -f.y;
    result.at(2, 2) = -f.z;
    result.at(0, 3) = -dot(s, eye);
    result.at(1, 3) = -dot(u, eye);
    result.at(2, 3) = dot(f, eye);
    return result;
}

/**
 * The matrix that transforms normals under `modelMatrix`: inverse transpose of its linear part,
 * so non-uniform scale keeps normals perpendicular. The linear part itself when singular.
 */
[[nodiscard]] inline Mat4 normalMatrix(const Mat4& modelMatrix) noexcept {
    Mat4 linear = modelMatrix;
    linear.at(0, 3) = linear.at(1, 3) = linear.at(2, 3) = 0.0F;
    std::optional<Mat4> inv = inverse(linear);
    return inv ? transpose(*inv) : linear;
}

} // namespace math
