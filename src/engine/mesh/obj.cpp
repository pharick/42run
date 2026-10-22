#include "engine/mesh/obj.hpp"

#include "engine/io/io.hpp"

#include <array>
#include <charconv>
#include <iostream>
#include <limits>
#include <map>
#include <system_error>

namespace engine {

std::size_t MeshData::triangleCount() const {
    return indices.size() / 3;
}

namespace {

struct ObjLists {
    std::vector<math::Vec3> positions;
    std::vector<math::Vec3> normals;
    std::vector<math::Vec2> uvs;
    std::map<std::array<int, 3>, std::uint32_t> corners;
};

std::string_view nextToken(std::string_view& rest) {
    const auto start = rest.find_first_not_of(" \t");
    if (start == std::string_view::npos) {
        rest = {};
        return {};
    }
    rest.remove_prefix(start);
    const auto len = rest.find_first_of(" \t");
    const std::string_view token = rest.substr(0, len);
    rest.remove_prefix(token.size());
    return token;
}

bool parseFloat(std::string_view token, float& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    return ec == std::errc{} && ptr == token.data() + token.size();
}

bool parseInt(std::string_view token, int& out) {
    const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), out);
    return ec == std::errc{} && ptr == token.data() + token.size();
}

bool parseVec3(std::string_view& rest, math::Vec3& out) {
    std::string_view token = nextToken(rest);
    if (!parseFloat(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    if (!parseFloat(token, out.y)) {
        return false;
    }
    token = nextToken(rest);
    return parseFloat(token, out.z);
}

bool parseVec2(std::string_view& rest, math::Vec2& out) {
    std::string_view token = nextToken(rest);
    if (!parseFloat(token, out.x)) {
        return false;
    }
    token = nextToken(rest);
    return parseFloat(token, out.y);
}

bool parseCorner(std::string_view token, const ObjLists& lists, std::array<int, 3>& out) {
    const std::size_t firstSlash = token.find('/');
    if (firstSlash == std::string_view::npos) {
        return false;
    }
    const std::string_view posToken = token.substr(0, firstSlash);
    if (!parseInt(posToken, out[0]) || out[0] <= 0 ||
        static_cast<std::size_t>(out[0]) > lists.positions.size()) {
        return false;
    }
    const std::size_t secondSlash = token.find('/', firstSlash + 1);
    if (secondSlash == std::string_view::npos) {
        return false;
    }
    const std::string_view uvToken = token.substr(firstSlash + 1, secondSlash - firstSlash - 1);
    if (!parseInt(uvToken, out[1]) || out[1] <= 0 ||
        static_cast<std::size_t>(out[1]) > lists.uvs.size()) {
        return false;
    }
    const std::string_view normalToken = token.substr(secondSlash + 1);
    return parseInt(normalToken, out[2]) && out[2] > 0 &&
           static_cast<std::size_t>(out[2]) <= lists.normals.size();
}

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

std::optional<MeshData> fail(std::string_view name, int line, std::string_view message) {
    std::cerr << "Failed to parse OBJ file '" << name << "' at line " << line << ": " << message
              << "\n";
    return std::nullopt;
}

// One line without its terminator ("\n" or "\r\n"). Blank lines come back empty rather than
// being skipped, so the caller's line counter stays in step with the file.
std::string_view nextLine(std::string_view& data) {
    const std::size_t end = data.find('\n');
    std::string_view line = data.substr(0, end);
    data.remove_prefix(end == std::string_view::npos ? data.size() : end + 1);
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    return line;
}

// Applies one line to the lists / mesh. Returns nullptr on success, else the reason for fail().
const char* parseLine(std::string_view line, ObjLists& lists, MeshData& mesh) {
    const std::string_view token = nextToken(line);
    if (token.empty() || token[0] == '#') {
        return nullptr;
    }
    if (token == "v") {
        math::Vec3 position{};
        if (!parseVec3(line, position)) {
            return "Failed to parse vertex position";
        }
        lists.positions.push_back(position);
    } else if (token == "vn") {
        math::Vec3 normal{};
        if (!parseVec3(line, normal)) {
            return "Failed to parse vertex normal";
        }
        lists.normals.push_back(normal);
    } else if (token == "vt") {
        math::Vec2 uv{};
        if (!parseVec2(line, uv)) {
            return "Failed to parse texture coordinate";
        }
        lists.uvs.push_back(uv);
    } else if (token == "f") {
        if (!parseFace(line, lists, mesh)) {
            return "Failed to parse face";
        }
    }
    return nullptr; // o, g, s, usemtl, mtllib: ignored
}

} // namespace

std::optional<MeshData> parseObj(std::string_view data, std::string_view name) {
    MeshData mesh{};
    mesh.boundsMin = math::Vec3{
        .x = std::numeric_limits<float>::max(),
        .y = std::numeric_limits<float>::max(),
        .z = std::numeric_limits<float>::max(),
    };
    mesh.boundsMax = math::Vec3{
        .x = std::numeric_limits<float>::lowest(),
        .y = std::numeric_limits<float>::lowest(),
        .z = std::numeric_limits<float>::lowest(),
    };

    ObjLists lists{};

    int lineNumber{0};
    while (!data.empty()) {
        ++lineNumber;
        if (const char* reason = parseLine(nextLine(data), lists, mesh); reason != nullptr) {
            return fail(name, lineNumber, reason);
        }
    }
    if (mesh.indices.empty()) {
        return fail(name, lineNumber, "No faces");
    }

    return mesh;
}

std::optional<MeshData> loadObj(const std::filesystem::path& path) {
    const auto data = engine::readFile(path);
    if (!data) {
        std::cerr << "Failed to read OBJ file '" << path.string() << "'\n";
        return std::nullopt;
    }
    return parseObj(std::string_view(reinterpret_cast<const char*>(data->data()), data->size()),
                    path.string());
}

} // namespace engine
