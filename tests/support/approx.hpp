// Approximate comparison of floats, vectors and matrices, as functions and as a Catch2 matcher,
// with the printers that make a failure readable: Catch prints "{?}" for a type that has no
// operator<<.
//
// Usage: `CHECK_THAT(actual, approx::isApprox(expected, tolerance))` prints both sides when it
// fails. A file that compares with one tolerance throughout wraps it once, as test_math.cpp does:
//
//     template <typename T>
//     approx::Matcher<T> IsApprox(T expected, float tol = kTol) {
//         return approx::isApprox(expected, tol);
//     }
#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cmath>
#include <sstream>
#include <string>

namespace Catch {
template <>
struct StringMaker<math::Vec2> {
    static std::string convert(const math::Vec2& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ")";
        return out.str();
    }
};
template <>
struct StringMaker<math::Vec3> {
    static std::string convert(const math::Vec3& v) {
        std::ostringstream out;
        out << "(" << v.x << ", " << v.y << ", " << v.z << ")";
        return out.str();
    }
};
template <>
struct StringMaker<math::Mat4> {
    static std::string convert(const math::Mat4& m) {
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

namespace approx {

/** True when `a` and `b` differ by `tol` at the most. */
[[nodiscard]] inline bool approxEq(float a, float b, float tol) {
    return std::fabs(a - b) <= tol;
}

/** Component by component. */
[[nodiscard]] inline bool approxEq(math::Vec3 a, math::Vec3 b, float tol) {
    return approxEq(a.x, b.x, tol) && approxEq(a.y, b.y, tol) && approxEq(a.z, b.z, tol);
}

/** Element by element. */
[[nodiscard]] inline bool approxEq(const math::Mat4& a, const math::Mat4& b, float tol) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!approxEq(a.at(r, c), b.at(r, c), tol)) {
                return false;
            }
        }
    }
    return true;
}

/** Matches a float, a Vec3 or a Mat4 within a tolerance, and prints the expected value. */
template <typename T>
class Matcher final : public Catch::Matchers::MatcherGenericBase {
public:
    explicit Matcher(T expected, float tol) : expected_{expected}, tol_{tol} {}

    [[nodiscard]] bool match(const T& actual) const { return approxEq(actual, expected_, tol_); }

    [[nodiscard]] std::string describe() const override {
        return "is approximately " + Catch::StringMaker<T>::convert(expected_);
    }

private:
    T expected_;
    float tol_;
};

template <typename T>
[[nodiscard]] Matcher<T> isApprox(T expected, float tol) {
    return Matcher<T>(expected, tol);
}

} // namespace approx
