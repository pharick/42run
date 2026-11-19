#pragma once

#include "engine/gpu/mesh.hpp"
#include "game/world/kit.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <vector>

namespace game {

/**
 * Every kit asset's OBJ uploaded once, in kit order. Owns the Meshes; ids stay valid for the
 * registry's lifetime. Needs a current GL context.
 */
class MeshRegistry {
public:
    /**
     * Loads <assetRoot>/<asset.file> for every asset of `kit`.
     * Prints the reason and returns nullopt on failure.
     * Prints the number of meshes and triangles loaded, and the time taken, on success.
     */
    [[nodiscard]] static std::optional<MeshRegistry> load(const Kit& kit,
                                                          const std::filesystem::path& assetRoot);

    MeshRegistry(const MeshRegistry&) = delete;
    MeshRegistry(MeshRegistry&&) noexcept = default;

    MeshRegistry& operator=(const MeshRegistry&) = delete;
    MeshRegistry& operator=(MeshRegistry&&) noexcept = default;

    ~MeshRegistry() = default;

    /** The mesh for id; precondition: id < size(). */
    [[nodiscard]] const engine::Mesh& mesh(AssetId id) const noexcept;
    /** How many meshes: one per kit asset. */
    [[nodiscard]] std::size_t size() const noexcept;
    /** The triangles of all meshes together. */
    [[nodiscard]] std::size_t triangleCount() const noexcept;

private:
    MeshRegistry() = default;

    std::vector<engine::Mesh> meshes_;
    std::size_t triangleCount_{0};
};

} // namespace game
