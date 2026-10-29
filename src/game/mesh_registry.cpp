#include "game/mesh_registry.hpp"

#include <chrono>
#include <iostream>

namespace game {

std::optional<MeshRegistry> MeshRegistry::load(const Kit& kit,
                                               const std::filesystem::path& assetRoot) {
    MeshRegistry registry;
    registry.meshes_.reserve(kit.assets().size());
    registry.names_.reserve(kit.assets().size());

    const auto start = std::chrono::steady_clock::now();

    for (const KitAsset& asset : kit.assets()) {
        std::optional<engine::MeshData> meshData = engine::loadObj(assetRoot / asset.file);
        if (!meshData) {
            return std::nullopt;
        }
        registry.triangleCount_ += meshData->triangleCount();
        registry.meshes_.emplace_back(*meshData);
        registry.names_.push_back(asset.name);
    }

    const auto end = std::chrono::steady_clock::now();
    const std::chrono::duration<double, std::milli> elapsed = end - start;
    std::cout << "game: loaded " << registry.meshes_.size() << " meshes, "
              << registry.triangleCount_ << " triangles in " << elapsed.count() << " ms\n";

    return registry;
}

std::optional<MeshId> MeshRegistry::find(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] == name) {
            return i;
        }
    }
    return std::nullopt;
}

const engine::Mesh& MeshRegistry::mesh(MeshId id) const noexcept {
    return meshes_[id];
}

std::size_t MeshRegistry::size() const noexcept {
    return meshes_.size();
}

std::size_t MeshRegistry::triangleCount() const noexcept {
    return triangleCount_;
}

} // namespace game
