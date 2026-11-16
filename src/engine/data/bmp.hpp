#pragma once

#include "engine/data/image.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace engine {

/**
 * Decodes an uncompressed, bottom-up, 24-bit BMP. `name` labels diagnostics. On error prints
 * "<name>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<Image> parseBmp(std::span<const std::uint8_t> bytes,
                                            std::string_view name);
/** readFile + parseBmp; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<Image> loadBmp(const std::filesystem::path& path);

} // namespace engine
