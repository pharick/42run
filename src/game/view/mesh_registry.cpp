#include "game/view/mesh_registry.hpp"

#include "engine/data/obj.hpp"

#include <chrono>
#include <iostream>

namespace game {

std::optional<MeshRegistry> MeshRegistry::load(const Kit& kit,
                                               const std::filesystem::path& assetRoot) {
    MeshRegistry registry;
    registry.meshes_.reserve(kit.assets().size());

    const auto start = std::chrono::steady_clock::now();

    for (const KitAsset& asset : kit.assets()) {
        std::optional<engine::MeshData> meshData = engine::loadObj(assetRoot / asset.file);
        if (!meshData) {
            return std::nullopt; // loadObj printed the reason
        }
        registry.triangleCount_ += meshData->triangleCount();
        registry.meshes_.emplace_back(*meshData);
    }

    const auto end = std::chrono::steady_clock::now();
    const std::chrono::duration<double, std::milli> elapsed = end - start;
    std::cout << "game: loaded " << registry.meshes_.size() << " meshes, "
              << registry.triangleCount_ << " triangles in " << elapsed.count() << " ms\n";

    return registry;
}

const engine::Mesh& MeshRegistry::mesh(AssetId id) const noexcept {
    return meshes_[id];
}

std::size_t MeshRegistry::size() const noexcept {
    return meshes_.size();
}

std::size_t MeshRegistry::triangleCount() const noexcept {
    return triangleCount_;
}

} // namespace game
