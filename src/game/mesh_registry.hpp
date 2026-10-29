#pragma once

#include "engine/mesh.hpp"
#include "game/kit.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/** Index of a mesh in the MeshRegistry: the asset's position in the Kit. */
using MeshId = std::size_t;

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

    /** The id of the asset called `name`, or nullopt. */
    [[nodiscard]] std::optional<MeshId> find(std::string_view name) const noexcept;
    /** The mesh for id; precondition: id < size(). */
    [[nodiscard]] const engine::Mesh& mesh(MeshId id) const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    /** Sum over all meshes. */
    [[nodiscard]] std::size_t triangleCount() const noexcept;

private:
    MeshRegistry() = default;

    std::vector<engine::Mesh> meshes_;
    std::vector<std::string> names_;
    std::size_t triangleCount_{0};
};

} // namespace game
