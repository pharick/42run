// What the two rig tests share, test_character.cpp and test_companion.cpp: the matchers, where a
// part of a posed rig lands, the kit text a rig is built from, and a rig's real meshes as points.
// The helpers that touch a rig's own types are templates over them, so CharacterRig and
// CompanionRig both fit.
//
// Usage: name each helper once at the top of the test, `using rig::pivot;`, and call it bare. The
// tests call their rig `rig`, and `rig::pivot(rig.pose(...), ...)` next to that reads badly.
#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh_data.hpp"
#include "engine/obj.hpp"
#include "game/kit.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rig {

inline constexpr double kEps = 1e-5; // the default tolerance
inline constexpr math::Vec3 kOrigin{math::Vec3(0.0F, 0.0F, 0.0F)};

/** WithinAbs takes doubles; these spell the float to double promotion out (-Wdouble-promotion). */
inline Catch::Matchers::WithinAbsMatcher within(double want, double eps = kEps) {
    return Catch::Matchers::WithinAbs(want, eps);
}
inline Catch::Matchers::WithinAbsMatcher within(float want, double eps = kEps) {
    return Catch::Matchers::WithinAbs(static_cast<double>(want), eps);
}

/** Degrees to radians. */
constexpr float deg(float degrees) {
    return math::radians(degrees);
}

/** The matrix of part `p` in a posed rig. */
template <std::size_t N, typename Part>
const math::Mat4& part(const std::array<math::Mat4, N>& m, Part p) {
    return m.at(static_cast<std::size_t>(p));
}

/** Where a part's own origin (its pivot, the joint it turns about) lands in the world. */
template <std::size_t N, typename Part>
math::Vec3 pivot(const std::array<math::Mat4, N>& m, Part p) {
    return math::transformPoint(part(m, p), kOrigin);
}

/** Where a point of a part's own mesh lands in the world. */
template <std::size_t N, typename Part>
math::Vec3 pointOf(const std::array<math::Mat4, N>& m, Part p, math::Vec3 local) {
    return math::transformPoint(part(m, p), local);
}

/** Checks `got` against `want`, component by component. */
inline void checkVec(math::Vec3 got, math::Vec3 want, double eps = kEps) {
    CHECK_THAT(got.x, within(want.x, eps));
    CHECK_THAT(got.y, within(want.y, eps));
    CHECK_THAT(got.z, within(want.z, eps));
}

/** The parts whose matrix differs between two sets. `Part` is named by the caller. */
template <typename Part, std::size_t N>
std::set<Part> movedParts(const std::array<math::Mat4, N>& a, const std::array<math::Mat4, N>& b) {
    std::set<Part> out;
    for (std::size_t i = 0; i < N; ++i) {
        if (!(a.at(i) == b.at(i))) {
            out.insert(static_cast<Part>(i));
        }
    }
    return out;
}

/** One part asset of a rig, as its kit lines. */
struct AssetLines {
    std::string_view name;
    std::string_view sockets; // its attach lines
};

/** The `asset` line of `name`. The bounds are not read by a rig. */
inline std::string assetLine(std::string_view name) {
    return "asset " + std::string(name) + " models/" + std::string(name) +
           ".obj 12 0 0 0 1 1 1 none\n";
}

/**
 * The smallest kit a rig can be built from: a filler asset, so that no part sits at kit position
 * 0 by luck, then `parts` in order. `withoutSocket` drops the attach line that holds that text,
 * `withoutAsset` a whole asset with its sockets.
 */
inline std::string kitText(std::span<const AssetLines> parts, std::string_view withoutSocket = "",
                           std::string_view withoutAsset = "") {
    std::string text = assetLine("crate");
    for (const AssetLines& asset : parts) {
        if (asset.name == withoutAsset) {
            continue;
        }
        text += assetLine(asset.name);
        std::string_view rest = asset.sockets;
        while (!rest.empty()) {
            const std::size_t end = rest.find('\n') + 1;
            const std::string_view line = rest.substr(0, end);
            if (withoutSocket.empty() || line.find(withoutSocket) == std::string_view::npos) {
                text += line;
            }
            rest.remove_prefix(end);
        }
    }
    return text;
}

/**
 * A rig built the only way there is: `Rig::create` on a kit, here one loaded from `text`. No
 * model file is opened, so the models need not exist. Aborts when the kit or the rig fails.
 */
template <typename Rig>
Rig make(std::string_view text) {
    const TempDir tmp;
    game::Kit kit;
    if (!kit.load(tmp.write("rig.txt", text))) {
        std::abort();
    }
    const std::optional<Rig> made = Rig::create(kit);
    if (!made) {
        std::abort();
    }
    return *made;
}

/** A rig's real meshes, as the vertices of each part: where the body is, not only the joints. */
template <typename Rig>
struct Vertices {
    using Matrices = std::array<math::Mat4, Rig::kPartCount>;

    std::array<std::vector<math::Vec3>, Rig::kPartCount> parts;

    /** The lowest point of one posed part, world y. */
    [[nodiscard]] float lowestOf(const Matrices& m, typename Rig::Part p) const {
        float low = 1.0e9F;
        for (const math::Vec3& v : parts.at(static_cast<std::size_t>(p))) {
            low = std::min(low, math::transformPoint(part(m, p), v).y);
        }
        return low;
    }
    /** The lowest point of the posed body, world y. */
    [[nodiscard]] float lowest(const Matrices& m) const {
        float low = 1.0e9F;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            low = std::min(low, lowestOf(m, static_cast<typename Rig::Part>(i)));
        }
        return low;
    }
    /** The point of the posed body furthest ahead, world z: the smallest, the run goes to -z. */
    [[nodiscard]] float foremost(const Matrices& m) const {
        float front = 1.0e9F;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            for (const math::Vec3& v : parts.at(i)) {
                front = std::min(front, math::transformPoint(m.at(i), v).z);
            }
        }
        return front;
    }
};

/**
 * The vertices of the OBJ file behind each part of `built`, a rig made from `kit`, read under the
 * asset root `root`. Aborts when a file does not load: it runs in a static initialiser, where
 * REQUIRE cannot.
 */
template <typename Rig>
Vertices<Rig> partVertices(const Rig& built, const game::Kit& kit,
                           const std::filesystem::path& root) {
    Vertices<Rig> out;
    for (std::size_t i = 0; i < Rig::kPartCount; ++i) {
        const std::optional<engine::MeshData> mesh =
            engine::loadObj(root / kit.assets()[built.meshes().at(i)].file);
        if (!mesh) {
            std::abort();
        }
        for (const engine::Vertex& v : mesh->vertices) {
            out.parts.at(i).push_back(v.position);
        }
    }
    return out;
}

} // namespace rig
