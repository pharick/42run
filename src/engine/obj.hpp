#pragma once

#include "engine/math/vec.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <type_traits>
#include <vector>

namespace engine {

/** One vertex as the VBO stores it: position, normal, uv; 32 bytes, standard layout. */
struct Vertex {
    math::Vec3 position;
    math::Vec3 normal;
    math::Vec2 uv;

    bool operator==(const Vertex& other) const = default;
};
static_assert(std::is_standard_layout_v<Vertex>);
static_assert(sizeof(Vertex) == 8 * sizeof(float));

/**
 * A triangle mesh on the CPU: vertices, uint32 indices (three per triangle) and the position
 * bounds.
 */
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    math::Vec3 boundsMin;
    math::Vec3 boundsMax;

    [[nodiscard]] std::size_t triangleCount() const;
};

/**
 * Parses Wavefront OBJ text: v, vn, vt and triangle faces "f p/t/n p/t/n p/t/n" (other keywords are
 * ignored); equal corners share a vertex. `name` labels diagnostics. On error prints
 * "<name>:<line>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<MeshData> parseObj(std::string_view data, std::string_view name);
/** readFile + parseObj; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<MeshData> loadObj(const std::filesystem::path& path);

} // namespace engine
