// M1.8: math::normalMatrix (inverse-transpose for normals), engine::toonRamp (CPU mirror of the
// fragment shader's 3-step ramp) and the default directional light. The "done when" of the step
// (rotating spirit_house shows three distinct bands) is checked on the mesh data under the same
// light and ramp the shader uses, without a GL context.

#include "engine/io.hpp"
#include "engine/lighting.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh_data.hpp"
#include "engine/obj.hpp"
#include "engine/renderer.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using engine::kDefaultLight;
using engine::toonRamp;
using math::Mat4;
using math::Vec3;

namespace fs = std::filesystem;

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

// The band a face with world-space normal `n` lands in under the default light.
float bandOf(Vec3 n) {
    return toonRamp(std::max(math::dot(math::normalize(n), kDefaultLight.direction), 0.0F));
}

std::string readText(const fs::path& path) {
    std::error_code ec;
    const std::optional<std::string> text = engine::readTextFile(path, ec);
    REQUIRE(text.has_value());
    return text.value_or(std::string{});
}

} // namespace

// ------------------------------------------------------------------ normalMatrix
TEST_CASE("normalMatrix is the model matrix itself for rigid transforms", "[engine][lighting]") {
    SECTION("identity") {
        CHECK_THAT(math::normalMatrix(Mat4::identity()), IsApprox(Mat4::identity()));
    }

    SECTION("a pure rotation: inverse-transpose of an orthonormal matrix is the matrix") {
        const Mat4 r = math::rotateY(0.7F) * math::rotateX(-0.3F);
        CHECK_THAT(math::normalMatrix(r), IsApprox(r));
    }

    SECTION("translation is dropped, it must never move a direction") {
        const Mat4 t = math::translate(v3(3.0F, -2.0F, 10.0F));
        CHECK_THAT(math::normalMatrix(t), IsApprox(Mat4::identity()));

        const Mat4 rt = t * math::rotateZ(1.1F);
        const Mat4 n = math::normalMatrix(rt);
        CHECK_THAT(n.at(0, 3), IsApprox(0.0F));
        CHECK_THAT(n.at(1, 3), IsApprox(0.0F));
        CHECK_THAT(n.at(2, 3), IsApprox(0.0F));
        CHECK_THAT(n.at(3, 3), IsApprox(1.0F));
        CHECK_THAT(math::transformDirection(n, v3(0.0F, 1.0F, 0.0F)),
                   IsApprox(math::transformDirection(math::rotateZ(1.1F), v3(0.0F, 1.0F, 0.0F))));
    }
}

TEST_CASE("normalMatrix keeps normals perpendicular under non-uniform scale",
          "[engine][lighting]") {
    // A plane tilted 45 degrees in XY: normal (1,1,0)/sqrt2, a tangent (1,-1,0)/sqrt2.
    const Vec3 normal = math::normalize(v3(1.0F, 1.0F, 0.0F));
    const Vec3 tangent = math::normalize(v3(1.0F, -1.0F, 0.0F));
    REQUIRE_THAT(math::dot(normal, tangent), IsApprox(0.0F));

    const Mat4 model = math::translate(v3(0.0F, 0.0F, -5.0F)) * math::rotateY(0.4F) *
                       math::scale(v3(3.0F, 1.0F, 0.5F));

    const Vec3 tangentWorld = math::transformDirection(model, tangent);
    const Vec3 normalWorld = math::transformDirection(math::normalMatrix(model), normal);
    const Vec3 normalNaive = math::transformDirection(model, normal);

    SECTION("inverse-transpose: still perpendicular to the transformed surface") {
        CHECK_THAT(math::dot(math::normalize(normalWorld), math::normalize(tangentWorld)),
                   IsApprox(0.0F));
    }
    SECTION("the naive model-matrix transform is visibly wrong here") {
        CHECK(std::fabs(math::dot(math::normalize(normalNaive), math::normalize(tangentWorld))) >
              0.5F);
    }
    SECTION("uniform scale only changes the length, never the direction") {
        const Mat4 uniform = math::rotateX(0.9F) * math::scale(v3(2.0F, 2.0F, 2.0F));
        const Vec3 a =
            math::normalize(math::transformDirection(math::normalMatrix(uniform), normal));
        const Vec3 b = math::normalize(math::transformDirection(uniform, normal));
        CHECK_THAT(a, IsApprox(b));
    }
}

TEST_CASE("normalMatrix falls back to the linear part for a singular model", "[engine][lighting]") {
    const Mat4 flat = math::translate(v3(1.0F, 2.0F, 3.0F)) * math::scale(v3(1.0F, 0.0F, 1.0F));
    const Mat4 n = math::normalMatrix(flat); // must not crash or produce NaNs
    Mat4 expected = flat;
    expected.at(0, 3) = expected.at(1, 3) = expected.at(2, 3) = 0.0F;
    CHECK_THAT(n, IsApprox(expected));
    for (const float x : n.m) {
        CHECK_FALSE(std::isnan(x));
    }
}

// ------------------------------------------------------------------ toonRamp
TEST_CASE("toonRamp quantises the Lambert term into three plateaus", "[engine][lighting]") {
    STATIC_CHECK(toonRamp(0.0F) == engine::kRampShadow);
    STATIC_CHECK(toonRamp(0.249F) == engine::kRampShadow);
    STATIC_CHECK(toonRamp(0.25F) == engine::kRampMid);
    STATIC_CHECK(toonRamp(0.5F) == engine::kRampMid);
    STATIC_CHECK(toonRamp(0.649F) == engine::kRampMid);
    STATIC_CHECK(toonRamp(0.65F) == engine::kRampLit);
    STATIC_CHECK(toonRamp(1.0F) == engine::kRampLit);

    SECTION("plateaus are ordered and the thresholds sit between them") {
        STATIC_CHECK(0.0F < engine::kRampShadow);
        STATIC_CHECK(engine::kRampShadow < engine::kRampMid);
        STATIC_CHECK(engine::kRampMid < engine::kRampLit);
        STATIC_CHECK(engine::kRampLit == 1.0F);
        STATIC_CHECK(0.0F < engine::kRampShadowBelow);
        STATIC_CHECK(engine::kRampShadowBelow < engine::kRampLitAbove);
        STATIC_CHECK(engine::kRampLitAbove < 1.0F);
    }
    SECTION("monotonic, and only the three plateau values ever come out") {
        float previous = toonRamp(0.0F);
        std::set<float> seen;
        for (int i = 0; i <= 100; ++i) {
            const float d = static_cast<float>(i) / 100.0F;
            const float band = toonRamp(d);
            CHECK(band >= previous);
            previous = band;
            seen.insert(band);
        }
        CHECK(seen == std::set<float>{engine::kRampShadow, engine::kRampMid, engine::kRampLit});
    }
    SECTION("inputs outside [0,1] clamp to the end plateaus (the shader max() guards one side)") {
        CHECK(toonRamp(-0.3F) == engine::kRampShadow);
        CHECK(toonRamp(1.7F) == engine::kRampLit);
    }
}

// ------------------------------------------------------------------ the light
TEST_CASE("kDefaultLight is a unit vector that lights from above and the +X/+Z side",
          "[engine][lighting]") {
    const Vec3 l = kDefaultLight.direction;
    CHECK_THAT(math::length(l), IsApprox(1.0F, 1e-3F));
    CHECK(l.y > 0.0F); // from above: Y up
    CHECK(l.x > 0.0F);
    CHECK(l.z > 0.0F);

    // The axis-aligned faces of the kit fall into all three bands at once.
    CHECK(bandOf(v3(0.0F, 1.0F, 0.0F)) == engine::kRampLit);
    CHECK(bandOf(v3(1.0F, 0.0F, 0.0F)) == engine::kRampMid);
    CHECK(bandOf(v3(0.0F, 0.0F, 1.0F)) == engine::kRampMid);
    CHECK(bandOf(v3(-1.0F, 0.0F, 0.0F)) == engine::kRampShadow);
    CHECK(bandOf(v3(0.0F, 0.0F, -1.0F)) == engine::kRampShadow);
    CHECK(bandOf(v3(0.0F, -1.0F, 0.0F)) == engine::kRampShadow);
}

// ------------------------------------------------------------------ done when
TEST_CASE("spirit_house shows three distinct bands while it rotates",
          "[engine][lighting][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const auto loaded = engine::loadObj(root / "models" / "spirit_house.obj");
    REQUIRE(loaded.has_value());
    const engine::MeshData house = loaded.value_or(engine::MeshData{});
    REQUIRE(house.triangleCount() > 0);

    // Flat shading: every corner of a face carries the face normal, so one corner per triangle
    // is enough to know the band of the whole face.
    for (const float angle : {0.0F, 0.7F, 1.5F, 2.3F, 3.1F, 4.0F, 5.2F}) {
        INFO("rotateY(" << angle << ")");
        const Mat4 n = math::normalMatrix(math::rotateY(angle));
        std::set<float> bands;
        for (std::size_t i = 0; i < house.indices.size(); i += 3) {
            const Vec3 normal = house.vertices[house.indices[i]].normal;
            bands.insert(bandOf(math::transformDirection(n, normal)));
        }
        CHECK(bands.size() == 3);
        for (const float band : bands) {
            CHECK((band == engine::kRampShadow || band == engine::kRampMid ||
                   band == engine::kRampLit));
        }
    }
}

// ------------------------------------------------------------------ shader contract
TEST_CASE("the objects shaders agree with lighting.hpp", "[engine][lighting][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const std::string vert = readText(root / "shaders" / "objects.vert");
    const std::string frag = readText(root / "shaders" / "objects.frag");

    SECTION("the uniforms main.cpp uploads exist") {
        CHECK(vert.find("uniform mat4 uModelMatrix") != std::string::npos);
        CHECK(vert.find("uniform mat4 uViewProjectionMatrix") != std::string::npos);
        CHECK(vert.find("uniform mat4 uNormalMatrix") != std::string::npos);
        CHECK(frag.find("uniform vec3 uLightDirection") != std::string::npos);
        CHECK(frag.find("uniform sampler2D uPalette") != std::string::npos);
        CHECK(frag.find("uniform sampler2D uEmissiveLightMask") != std::string::npos);
    }
    SECTION("the normal goes through mat3 of the normal matrix, not through the MVP") {
        CHECK(vert.find("mat3(uNormalMatrix) * aNormal") != std::string::npos);
    }
    SECTION("the interpolated normal is re-normalised before the dot product") {
        CHECK(frag.find("normalize(vNormal)") != std::string::npos);
    }
    SECTION("brightness zones: the vertex shader declares what Renderer uploads (M3.7b)") {
        STATIC_CHECK(engine::Renderer::kMaxBrightnessZones == 16);
        STATIC_CHECK(engine::Renderer::kBrightnessBlend == 4.0F);
        CHECK(vert.find("uniform vec3 uBrightnessZones[16];") != std::string::npos);
        CHECK(vert.find("uniform int uBrightnessZoneCount;") != std::string::npos);
        CHECK(vert.find("const float kBrightnessBlend = 4.0;") != std::string::npos);
        CHECK(vert.find("out float vBrightness;") != std::string::npos);
        // From world z, not model z: a placed chunk's vertices must land on the track's zones.
        CHECK(vert.find("vBrightness = brightnessAt(worldPos.z);") != std::string::npos);
    }
    SECTION("point lights: the fragment shader declares what Renderer uploads (M3.7c)") {
        STATIC_CHECK(engine::Renderer::kMaxPointLights == 64);
        CHECK(vert.find("out vec3 vWorldPos;") != std::string::npos);
        CHECK(frag.find("in vec3 vWorldPos;") != std::string::npos);
        CHECK(frag.find("uniform vec4 uPointLightPositions[64];") != std::string::npos);
        CHECK(frag.find("uniform vec3 uPointLightColors[64];") != std::string::npos);
        CHECK(frag.find("uniform int uPointLightCount;") != std::string::npos);
    }
    SECTION("brightness scales the sun only, lamps add to it, emissive swatches ignore both") {
        CHECK(frag.find("in float vBrightness;") != std::string::npos);
        CHECK(frag.find("lighting(normal) * vBrightness + pointLighting(vWorldPos, normal)") !=
              std::string::npos);
        CHECK(frag.find("mix(litColor, baseColor, emissive)") != std::string::npos);
    }
    SECTION("fog: the fragment shader declares what Renderer uploads and blends last (M4.1)") {
        CHECK(frag.find("uniform vec3 uCameraPosition;") != std::string::npos);
        CHECK(frag.find("uniform vec3 uFogColor;") != std::string::npos);
        CHECK(frag.find("uniform float uFogStart;") != std::string::npos);
        CHECK(frag.find("uniform float uFogEnd;") != std::string::npos);
        // Distance from the eye in world space (vWorldPos is already there for the lamps), a
        // guarded divisor for the kNoFog passes, and the fog mix wraps the emissive mix so lamps
        // and screens fade with distance too.
        CHECK(frag.find("length(vWorldPos - uCameraPosition)") != std::string::npos);
        CHECK(frag.find("max(uFogEnd - uFogStart,") != std::string::npos);
        CHECK(frag.find("mix(mix(litColor, baseColor, emissive), uFogColor,") != std::string::npos);
    }
    SECTION("the ramp constants in objects.frag are the constants in lighting.hpp") {
        // A weak but cheap drift check: if a threshold or plateau changes in one place only,
        // its declaration disappears from the shader text.
        for (const std::string_view declaration :
             {"const float kRampShadowBelow = 0.25;", "const float kRampLitAbove = 0.65;",
              "const float kRampShadow = 0.35;", "const float kRampMid = 0.7;",
              "const float kRampLit = 1.0;", "const float kAmbient = 0.38;"}) {
            INFO(declaration);
            CHECK(frag.find(declaration) != std::string::npos);
        }
        STATIC_CHECK(engine::kRampShadowBelow == 0.25F);
        STATIC_CHECK(engine::kRampLitAbove == 0.65F);
        STATIC_CHECK(engine::kRampShadow == 0.35F);
        STATIC_CHECK(engine::kRampMid == 0.7F);
        STATIC_CHECK(engine::kRampLit == 1.0F);
    }
    SECTION("an emissive swatch skips the ramp: the mask at vUv mixes toward the base color") {
        // One read of the mask gives both channels (M4.12): red here, green for the glass.
        CHECK(frag.find("texture(uEmissiveLightMask, vUv).rg") != std::string::npos);
        CHECK(frag.find("float emissive = emissiveMask.r;") != std::string::npos);
        CHECK(frag.find("mix(litColor, baseColor, emissive)") != std::string::npos);
    }
    SECTION("glass (M4.12): alpha is the mask's green channel, raised where the view grazes") {
        // Opacity from the same mask and uv as the emissive bit: no new texture, no new uniform.
        CHECK(frag.find("float opacity = emissiveMask.g;") != std::string::npos);
        // The grazing term needs the direction from the fragment to the eye.
        CHECK(frag.find("normalize(uCameraPosition - vWorldPos)") != std::string::npos);
        // Fog mixes the color only; alpha leaves the shader as computed, not as a constant 1.
        CHECK(frag.find("uFogColor, 1 - fog), alpha);") != std::string::npos);
        CHECK(frag.find("), 1.0);") == std::string::npos);
    }
}
