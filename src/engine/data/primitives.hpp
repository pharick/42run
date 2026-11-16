#pragma once

#include "engine/data/mesh_data.hpp"

namespace engine {

/**
 * The unit cube [0,1]^3: 8 vertices, 12 triangles, counter-clockwise seen from outside. Normals
 * point from the centre through each corner; uv (0,0). For wireframes and debug draws.
 */
[[nodiscard]] MeshData unitCube();

/** One triangle covering the screen in clip space: (-1,-1), (3,-1), (-1,3), counter-clockwise. */
[[nodiscard]] MeshData fullScreenTriangle();

/**
 * The unit square from (0,0) to (1,1) in the z = 0 plane: 4 vertices, 2 triangles,
 * counter-clockwise seen from +z. Normals point along +z; uv equals the position. For the
 * interface quads.
 */
[[nodiscard]] MeshData unitQuad();

} // namespace engine
