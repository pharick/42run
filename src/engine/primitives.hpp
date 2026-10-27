#pragma once

#include "engine/obj.hpp"

namespace engine {

// Unit cube [0,1]^3, 8 vertices, 12 triangles, counter-clockwise seen from outside. Normals point
// from the centre through each corner; UV (0,0). For wireframes and debug draws.
[[nodiscard]] MeshData unitCube();

} // namespace engine
