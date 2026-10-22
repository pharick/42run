#pragma once

#include <cmath>

namespace math {

inline constexpr float kEpsilon = 1e-6F;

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
    return {
        .x = a.x + b.x,
        .y = a.y + b.y,
        .z = a.z + b.z,
    };
}

[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) noexcept {
    return {
        .x = a.x - b.x,
        .y = a.y - b.y,
        .z = a.z - b.z,
    };
}

[[nodiscard]] constexpr Vec3 operator-(Vec3 a) noexcept {
    return {
        .x = -a.x,
        .y = -a.y,
        .z = -a.z,
    };
}

[[nodiscard]] constexpr Vec3 operator*(Vec3 a, float b) noexcept {
    return {
        .x = a.x * b,
        .y = a.y * b,
        .z = a.z * b,
    };
}

[[nodiscard]] constexpr Vec3 operator*(float a, Vec3 b) noexcept {
    return {
        .x = a * b.x,
        .y = a * b.y,
        .z = a * b.z,
    };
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

[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) noexcept {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) noexcept {
    return {
        .x = (a.y * b.z) - (a.z * b.y),
        .y = (a.z * b.x) - (a.x * b.z),
        .z = (a.x * b.y) - (a.y * b.x),
    };
}

[[nodiscard]] constexpr float lengthSquared(Vec3 v) noexcept {
    return dot(v, v);
}

[[nodiscard]] inline float length(Vec3 v) noexcept {
    return std::sqrt(lengthSquared(v));
}

[[nodiscard]] inline Vec3 normalize(Vec3 v) noexcept {
    const float len2 = lengthSquared(v);
    if (len2 < kEpsilon * kEpsilon) {
        return {};
    }
    return v * (1.0F / std::sqrt(len2));
}

[[nodiscard]] constexpr Vec3 min(Vec3 a, Vec3 b) noexcept {
    return {
        .x = a.x < b.x ? a.x : b.x,
        .y = a.y < b.y ? a.y : b.y,
        .z = a.z < b.z ? a.z : b.z,
    };
}

[[nodiscard]] constexpr Vec3 max(Vec3 a, Vec3 b) noexcept {
    return {
        .x = a.x > b.x ? a.x : b.x,
        .y = a.y > b.y ? a.y : b.y,
        .z = a.z > b.z ? a.z : b.z,
    };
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
