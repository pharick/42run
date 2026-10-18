#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace engine {

[[nodiscard]] std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path);

}
