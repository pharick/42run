#include "engine/data/primitives.hpp"

#include <cstdint>

namespace engine {

MeshData unitCube() {
    MeshData data;
    for (std::uint32_t i = 0; i < 8; ++i) { // bit 0 = x, bit 1 = y, bit 2 = z
        const math::Vec3 corner(static_cast<float>(i & 1U), static_cast<float>((i >> 1U) & 1U),
                                static_cast<float>((i >> 2U) & 1U));
        data.vertices.push_back(Vertex{
            .position = corner,
            .normal = math::normalize(corner - math::Vec3(0.5F, 0.5F, 0.5F)),
            .uv = math::Vec2(0.0F, 0.0F),
        });
    }
    // Two triangles per face, counter-clockwise seen from outside (culling is off for lines,
    // but keep the convention).
    data.indices = {
        0, 2, 3, 0, 3, 1, // -Z
        4, 5, 7, 4, 7, 6, // +Z
        0, 4, 6, 0, 6, 2, // -X
        1, 3, 7, 1, 7, 5, // +X
        0, 1, 5, 0, 5, 4, // -Y
        2, 6, 7, 2, 7, 3, // +Y
    };
    data.boundsMin = math::Vec3(0.0F, 0.0F, 0.0F);
    data.boundsMax = math::Vec3(1.0F, 1.0F, 1.0F);
    return data;
}

MeshData fullScreenTriangle() {
    MeshData data;
    data.vertices = {
        Vertex{
            .position = math::Vec3(-1.0F, -1.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(0.0F, 0.0F),
        },
        Vertex{
            .position = math::Vec3(3.0F, -1.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(2.0F, 0.0F),
        },
        Vertex{
            .position = math::Vec3(-1.0F, 3.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(0.0F, 2.0F),
        },
    };
    data.indices = {0, 1, 2};
    return data;
}

MeshData unitQuad() {
    MeshData data;
    data.vertices = {
        Vertex{
            .position = math::Vec3(0.0F, 0.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(0.0F, 0.0F),
        },
        Vertex{
            .position = math::Vec3(1.0F, 0.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(1.0F, 0.0F),
        },
        Vertex{
            .position = math::Vec3(1.0F, 1.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(1.0F, 1.0F),
        },
        Vertex{
            .position = math::Vec3(0.0F, 1.0F, 0.0F),
            .normal = math::Vec3(0.0F, 0.0F, 1.0F),
            .uv = math::Vec2(0.0F, 1.0F),
        },
    };
    data.indices = {0, 1, 2, 0, 2, 3};
    data.boundsMin = math::Vec3(0.0F, 0.0F, 0.0F);
    data.boundsMax = math::Vec3(1.0F, 1.0F, 0.0F);
    return data;
}

} // namespace engine
