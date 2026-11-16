#pragma once

#include "engine/math/vec.hpp"

#include <cstddef>
#include <cstdint>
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
    std::size_t blendedIndexCount{0}; // trailing indices drawn blended; 0: all opaque

    [[nodiscard]] std::size_t triangleCount() const;
};

} // namespace engine
