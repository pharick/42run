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

struct Vertex {
    math::Vec3 position;
    math::Vec3 normal;
    math::Vec2 uv;

    bool operator==(const Vertex& other) const = default;
};
static_assert(std::is_standard_layout_v<Vertex>);
static_assert(sizeof(Vertex) == 8 * sizeof(float));

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    math::Vec3 boundsMin;
    math::Vec3 boundsMax;

    [[nodiscard]] std::size_t triangleCount() const;
};

[[nodiscard]] std::optional<MeshData> parseObj(std::string_view data, std::string_view name);
[[nodiscard]] std::optional<MeshData> loadObj(const std::filesystem::path& path);

} // namespace engine
