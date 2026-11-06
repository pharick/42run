#pragma once

#include <array>
#include <cstdint>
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

} // namespace engine
