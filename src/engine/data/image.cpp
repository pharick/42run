#include "engine/data/image.hpp"

namespace engine {

std::array<std::uint8_t, 3> Image::pixel(int x, int yFromBottom) const {
    if (x < 0 || x >= width || yFromBottom < 0 || yFromBottom >= height) {
        return {0, 0, 0};
    }
    const std::size_t index =
        (static_cast<std::size_t>(yFromBottom) * static_cast<std::size_t>(width)) +
        static_cast<std::size_t>(x);
    const std::size_t rgbIndex = index * kBytesPerPixel;
    return {rgb[rgbIndex], rgb[rgbIndex + 1], rgb[rgbIndex + 2]};
}

} // namespace engine
