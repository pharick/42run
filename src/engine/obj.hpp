#pragma once

#include "engine/mesh_data.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>

namespace engine {

/**
 * Parses Wavefront OBJ text: v, vn, vt and triangle faces "f p/t/n p/t/n p/t/n" (other keywords are
 * ignored); equal corners share a vertex. `name` labels diagnostics. On error prints
 * "<name>:<line>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<MeshData> parseObj(std::string_view data, std::string_view name);
/** readFile + parseObj; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<MeshData> loadObj(const std::filesystem::path& path);

} // namespace engine
