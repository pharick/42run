#pragma once

#include "engine/math/vec.hpp"

#include <cstdint>

namespace game {

/** Mint's faces, in the order tools/portraits.py packs them: alphabetical, row by row. */
enum class Face : std::uint8_t {
    Focus,
    Grin,
    Ouch,
    Panic,
    Smug,
    Teary,
    Wow,
    Yikes,
};

inline constexpr int kFaceCount{8};
inline constexpr int kFaceColumns{4};      // cells across the picture atlas
inline constexpr int kFaceRows{2};         // cells down it
inline constexpr int kFaceCellPixels{256}; // one cell's side, texels
static_assert(kFaceColumns * kFaceRows == kFaceCount, "the grid holds every face");

/**
 * The cell of `face` in the picture atlas, texture coordinates x, y, width, height, inset by
 * half a texel on every side.
 */
[[nodiscard]] constexpr math::Vec4 faceCell(Face face) noexcept {
    // The atlas in texels. It is not square, so a texel is a different step along x and y.
    constexpr float kAtlasWidth{static_cast<float>(kFaceColumns * kFaceCellPixels)};
    constexpr float kAtlasHeight{static_cast<float>(kFaceRows * kFaceCellPixels)};

    // Row by row from the top-left. Texture y counts from the bottom, so row 0 is the upper one.
    const int index = static_cast<int>(face);
    const int column = index % kFaceColumns;
    const int rowFromBottom = kFaceRows - 1 - (index / kFaceColumns);

    // Half a texel in from every edge, measured in texels, then divided by the atlas' size.
    const float left = static_cast<float>(column * kFaceCellPixels) + 0.5F;
    const float bottom = static_cast<float>(rowFromBottom * kFaceCellPixels) + 0.5F;
    const float side = static_cast<float>(kFaceCellPixels) - 1.0F;
    return math::Vec4(left / kAtlasWidth, bottom / kAtlasHeight, side / kAtlasWidth,
                      side / kAtlasHeight);
}

} // namespace game
