#pragma once

#include "engine/math/vec.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

namespace math {

/** A 4x4 float matrix in column-major order, as OpenGL expects it. Zero by default. */
struct Mat4 {
    std::array<float, 16> m{}; // column-major: m[(col * 4) + row]

    [[nodiscard]] static constexpr Mat4 identity() noexcept {
        return {
            .m =
                {
                    1.0F, 0.0F, 0.0F, 0.0F, // column 0
                    0.0F, 1.0F, 0.0F, 0.0F, // column 1
                    0.0F, 0.0F, 1.0F, 0.0F, // column 2
                    0.0F, 0.0F, 0.0F, 1.0F  // column 3
                },
        };
    }

    /** The element at (`row`, `col`). */
    [[nodiscard]] constexpr float& at(int row, int col) noexcept { return m[(col * 4) + row]; }

    [[nodiscard]] constexpr float at(int row, int col) const noexcept { return m[(col * 4) + row]; }

    /** Column-major storage, for glUniformMatrix4fv. */
    [[nodiscard]] constexpr const float* data() const noexcept { return m.data(); }

    bool operator==(const Mat4&) const = default;
};

[[nodiscard]] constexpr Mat4 operator*(const Mat4& a, const Mat4& b) noexcept {
    Mat4 result{};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0.0F;
            for (int k = 0; k < 4; ++k) {
                sum += a.at(row, k) * b.at(k, col);
            }
            result.at(row, col) = sum;
        }
    }
    return result;
}

[[nodiscard]] constexpr Vec4 operator*(const Mat4& m, Vec4 v) noexcept {
    return {
        .x = (m.at(0, 0) * v.x) + (m.at(0, 1) * v.y) + (m.at(0, 2) * v.z) + (m.at(0, 3) * v.w),
        .y = (m.at(1, 0) * v.x) + (m.at(1, 1) * v.y) + (m.at(1, 2) * v.z) + (m.at(1, 3) * v.w),
        .z = (m.at(2, 0) * v.x) + (m.at(2, 1) * v.y) + (m.at(2, 2) * v.z) + (m.at(2, 3) * v.w),
        .w = (m.at(3, 0) * v.x) + (m.at(3, 1) * v.y) + (m.at(3, 2) * v.z) + (m.at(3, 3) * v.w),
    };
}

/** Transforms the point `p` by `m` (homogeneous w = 1; the result's w is dropped). */
[[nodiscard]] constexpr Vec3 transformPoint(const Mat4& m, Vec3 p) noexcept {
    const Vec4 r = m * Vec4(p.x, p.y, p.z, 1.0F);
    return Vec3(r.x, r.y, r.z);
}

/** Transforms the direction `d` by `m` (homogeneous w = 0: translation does not apply). */
[[nodiscard]] constexpr Vec3 transformDirection(const Mat4& m, Vec3 d) noexcept {
    const Vec4 result = m * Vec4(d.x, d.y, d.z, 0.0F);
    return Vec3(result.x, result.y, result.z);
}

[[nodiscard]] constexpr Mat4 transpose(const Mat4& m) noexcept {
    Mat4 result{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            result.at(r, c) = m.at(c, r);
        }
    }
    return result;
}

/** Gauss-Jordan inverse; nullopt when `m` is singular (a pivot below kEpsilon). */
[[nodiscard]] inline std::optional<Mat4> inverse(const Mat4& m) noexcept {
    // Compute the inverse of a 4x4 matrix using the Gauss-Jordan elimination method.
    Mat4 inv = Mat4::identity();
    Mat4 a = m;

    for (int i = 0; i < 4; ++i) {
        // Find the pivot row
        int pivotRow = i;
        for (int j = i + 1; j < 4; ++j) {
            if (std::abs(a.at(j, i)) > std::abs(a.at(pivotRow, i))) {
                pivotRow = j;
            }
        }

        // If the pivot is zero, the matrix is singular and cannot be inverted
        if (std::abs(a.at(pivotRow, i)) < kEpsilon) {
            return std::nullopt;
        }

        // Swap the current row with the pivot row
        if (pivotRow != i) {
            for (int j = 0; j < 4; ++j) {
                std::swap(a.at(i, j), a.at(pivotRow, j));
                std::swap(inv.at(i, j), inv.at(pivotRow, j));
            }
        }

        // Normalize the pivot row
        const float pivotValue = a.at(i, i);
        for (int j = 0; j < 4; ++j) {
            a.at(i, j) /= pivotValue;
            inv.at(i, j) /= pivotValue;
        }

        // Eliminate the other rows
        for (int j = 0; j < 4; ++j) {
            if (j != i) {
                const float factor = a.at(j, i);
                for (int k = 0; k < 4; ++k) {
                    a.at(j, k) -= factor * a.at(i, k);
                    inv.at(j, k) -= factor * inv.at(i, k);
                }
            }
        }
    }

    return inv;
}

} // namespace math
