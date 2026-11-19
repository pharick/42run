#pragma once

#include "engine/data/mesh_data.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>

namespace engine {

/** The material whose faces are blended; they must be the last faces in the file. */
inline constexpr std::string_view kBlendedMaterial{"glass"};

/**
 * Parses Wavefront OBJ text: v, vn, vt, triangle faces "f p/t/n p/t/n p/t/n" and usemtl (other
 * keywords are ignored); equal corners share a vertex. The faces after `usemtl glass` become the
 * mesh's blended tail, and no other material may follow them. `name` labels diagnostics. On error
 * prints "<name>:<line>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<MeshData> parseObj(std::string_view data, std::string_view name);
/** loadTextFile + parseObj; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<MeshData> loadObj(const std::filesystem::path& path);

} // namespace engine
