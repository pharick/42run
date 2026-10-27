#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace engine {

/** A decoded 24-bit image: `rgb` holds 3 bytes per pixel, rows bottom-up as BMP stores them. */
struct Image {
    int width{0};
    int height{0};
    std::vector<std::uint8_t> rgb;

    /** The RGB triple at column `x`, row `yFromBottom` (0 is the bottom row). */
    [[nodiscard]] std::array<std::uint8_t, 3> pixel(int x, int yFromBottom) const;
};

/**
 * Decodes an uncompressed, bottom-up, 24-bit BMP. `name` labels diagnostics. On error prints
 * "<name>: <reason>" and returns nullopt.
 */
[[nodiscard]] std::optional<Image> parseBmp(std::span<const std::uint8_t> bytes,
                                            std::string_view name);
/** readFile + parseBmp; prints the reason and returns nullopt on error. */
[[nodiscard]] std::optional<Image> loadBmp(const std::filesystem::path& path);

} // namespace engine
