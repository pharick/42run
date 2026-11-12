#pragma once

#include <cmath>

namespace math {

inline constexpr float kEpsilon = 1e-6F; // lengths below this count as zero

/** A 2D vector. */
struct Vec2 {
    float x{0.0F};
    float y{0.0F};

    bool operator==(const Vec2&) const = default;
};

/** A 3D vector. */
struct Vec3 {
    float x{0.0F};
    float y{0.0F};
    float z{0.0F};

    bool operator==(const Vec3&) const = default;
};

[[nodiscard]] constexpr Vec3 operator+(Vec3 a, Vec3 b) noexcept {
    return Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) noexcept {
    return Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

[[nodiscard]] constexpr Vec3 operator-(Vec3 a) noexcept {
    return Vec3(-a.x, -a.y, -a.z);
}

[[nodiscard]] constexpr Vec3 operator*(Vec3 a, float b) noexcept {
    return Vec3(a.x * b, a.y * b, a.z * b);
}

[[nodiscard]] constexpr Vec3 operator*(float a, Vec3 b) noexcept {
    return Vec3(a * b.x, a * b.y, a * b.z);
}

constexpr Vec3& operator+=(Vec3& a, Vec3 b) noexcept {
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}

constexpr Vec3& operator-=(Vec3& a, Vec3 b) noexcept {
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    return a;
}

constexpr Vec3& operator*=(Vec3& a, float b) noexcept {
    a.x *= b;
    a.y *= b;
    a.z *= b;
    return a;
}

constexpr Vec3& operator*=(Vec3& a, Vec3 b) noexcept {
    a.x *= b.x;
    a.y *= b.y;
    a.z *= b.z;
    return a;
}

[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) noexcept {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) noexcept {
    return Vec3((a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x));
}

[[nodiscard]] constexpr float lengthSquared(Vec3 v) noexcept {
    return dot(v, v);
}

[[nodiscard]] inline float length(Vec3 v) noexcept {
    return std::sqrt(lengthSquared(v));
}

/** The unit vector of `v`, or zero when `v` is shorter than kEpsilon. */
[[nodiscard]] inline Vec3 normalize(Vec3 v) noexcept {
    const float len2 = lengthSquared(v);
    if (len2 < kEpsilon * kEpsilon) {
        return {};
    }
    return v * (1.0F / std::sqrt(len2));
}

/** Component-wise minimum. */
[[nodiscard]] constexpr Vec3 min(Vec3 a, Vec3 b) noexcept {
    return Vec3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z);
}

/** Component-wise maximum. */
[[nodiscard]] constexpr Vec3 max(Vec3 a, Vec3 b) noexcept {
    return Vec3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z);
}

/** a + (b - a) * t. */
[[nodiscard]] constexpr Vec3 lerp(const Vec3& a, const Vec3& b, float t) noexcept {
    return Vec3(a.x + ((b.x - a.x) * t), a.y + ((b.y - a.y) * t), a.z + ((b.z - a.z) * t));
}

/** A 4D vector. */
struct Vec4 {
    float x{0.0F};
    float y{0.0F};
    float z{0.0F};
    float w{0.0F};

    bool operator==(const Vec4&) const = default;
};

} // namespace math
