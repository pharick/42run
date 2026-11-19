#include "engine/data/obj.hpp"

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"

#include <array>
#include <limits>
#include <map>
#include <optional>
#include <string>

namespace engine {

namespace {

/** What the lines read so far have given: the three attribute lists and the vertices built. */
struct ObjLists {
    std::vector<math::Vec3> positions;
    std::vector<math::Vec3> normals;
    std::vector<math::Vec2> uvs;
    std::map<std::array<int, 3>, std::uint32_t> corners; // a corner's triple to its vertex index
    std::optional<std::size_t> blendedStart; // indices before `usemtl glass`; empty: not seen
};

/**
 * Reads one face corner "p/t/n" into `out` as position, uv and normal index, in that order and
 * 1-based as the file has them. False when a part is missing or names no entry of `lists`.
 */
bool parseCorner(std::string_view token, const ObjLists& lists, std::array<int, 3>& out) {
    const std::size_t firstSlash = token.find('/');
    if (firstSlash == std::string_view::npos) {
        return false;
    }
    const std::string_view posToken = token.substr(0, firstSlash);
    if (!parseNumber(posToken, out[0]) || out[0] <= 0 ||
        static_cast<std::size_t>(out[0]) > lists.positions.size()) {
        return false;
    }
    const std::size_t secondSlash = token.find('/', firstSlash + 1);
    if (secondSlash == std::string_view::npos) {
        return false;
    }
    const std::string_view uvToken = token.substr(firstSlash + 1, secondSlash - firstSlash - 1);
    if (!parseNumber(uvToken, out[1]) || out[1] <= 0 ||
        static_cast<std::size_t>(out[1]) > lists.uvs.size()) {
        return false;
    }
    const std::string_view normalToken = token.substr(secondSlash + 1);
    return parseNumber(normalToken, out[2]) && out[2] > 0 &&
           static_cast<std::size_t>(out[2]) <= lists.normals.size();
}

/**
 * Reads the three corners of an `f` line and appends the triangle to `mesh`: a corner seen
 * before reuses its vertex, a new one adds a vertex and widens the bounds. False for a bad
 * corner or a face that is not a triangle.
 */
bool parseFace(std::string_view& rest, ObjLists& lists, MeshData& mesh) {
    std::array<std::uint32_t, 3> cornerIndices{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::string_view token = nextToken(rest);
        if (token.empty()) {
            return false;
        }
        std::array<int, 3> corner{};
        if (!parseCorner(token, lists, corner)) {
            return false;
        }
        const auto it = lists.corners.find(corner);
        if (it != lists.corners.end()) {
            cornerIndices[i] = it->second;
        } else {
            const auto vertexIndex = static_cast<std::uint32_t>(mesh.vertices.size());
            mesh.vertices.push_back(Vertex{
                .position = lists.positions[corner[0] - 1],
                .normal = lists.normals[corner[2] - 1],
                .uv = lists.uvs[corner[1] - 1],
            });
            mesh.boundsMin = math::min(mesh.boundsMin, mesh.vertices.back().position);
            mesh.boundsMax = math::max(mesh.boundsMax, mesh.vertices.back().position);
            lists.corners.insert({corner, vertexIndex});
            cornerIndices[i] = vertexIndex;
        }
    }
    std::string_view token = nextToken(rest);
    if (!token.empty()) {
        return false; // only triangles supported
    }
    mesh.indices.insert(mesh.indices.end(), cornerIndices.begin(), cornerIndices.end());
    return true;
}

/**
 * Applies a `usemtl` line: kBlendedMaterial opens the blended range at the indices read so far,
 * and no other material may follow it. Returns why the line is bad, or an empty string.
 */
std::string parseMaterial(std::string_view& rest, ObjLists& lists, const MeshData& mesh) {
    const std::string_view material = nextToken(rest);
    if (material.empty()) {
        return "bad material";
    }
    if (material == kBlendedMaterial) {
        if (!lists.blendedStart) { // a repeated line keeps the first start
            lists.blendedStart = mesh.indices.size();
        }
    } else if (lists.blendedStart) {
        // The blended part is one range at the end of the index buffer: nothing opaque after it.
        return "opaque faces after 'usemtl " + std::string(kBlendedMaterial) + "'";
    }
    return {};
}

/**
 * Applies one line to the lists and the mesh. Returns why the line is bad, or an empty string.
 */
std::string parseLine(std::string_view line, ObjLists& lists, MeshData& mesh) {
    const std::string_view token = nextToken(line);
    if (token.empty() || token[0] == '#') {
        return {};
    }
    if (token == "v") {
        math::Vec3 position{};
        if (!parseVec3(line, position)) {
            return "bad vertex position";
        }
        lists.positions.push_back(position);
    } else if (token == "vn") {
        math::Vec3 normal{};
        if (!parseVec3(line, normal)) {
            return "bad vertex normal";
        }
        lists.normals.push_back(normal);
    } else if (token == "vt") {
        math::Vec2 uv{};
        if (!parseVec2(line, uv)) {
            return "bad texture coordinate";
        }
        lists.uvs.push_back(uv);
    } else if (token == "f") {
        if (!parseFace(line, lists, mesh)) {
            return "bad face";
        }
    } else if (token == "usemtl") {
        return parseMaterial(line, lists, mesh);
    }
    return {}; // o, g, s, mtllib: ignored
}

} // namespace

std::optional<MeshData> parseObj(std::string_view data, std::string_view name) {
    MeshData mesh{};
    mesh.boundsMin =
        math::Vec3(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max());
    mesh.boundsMax =
        math::Vec3(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                   std::numeric_limits<float>::lowest());

    ObjLists lists{};

    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (std::string reason = parseLine(nextLine(data), lists, mesh); !reason.empty()) {
            return fail(name, lineNumber, reason);
        }
    }
    if (mesh.indices.empty()) {
        return fail(name, "no faces");
    }
    if (lists.blendedStart) {
        mesh.blendedIndexCount = mesh.indices.size() - *lists.blendedStart;
    }

    return mesh;
}

std::optional<MeshData> loadObj(const std::filesystem::path& path) {
    const std::optional<std::string> data = loadTextFile(path);
    if (!data) {
        return std::nullopt; // loadTextFile printed the reason
    }
    return parseObj(*data, path.string());
}

} // namespace engine
