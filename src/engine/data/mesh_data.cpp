#include "engine/data/mesh_data.hpp"

namespace engine {

std::size_t MeshData::triangleCount() const {
    return indices.size() / 3;
}

} // namespace engine
