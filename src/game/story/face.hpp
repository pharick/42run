#pragma once

#include <cstdint>

namespace game {

/** Mint's faces, in the order of the cells of portraits.bmp: alphabetical, row by row. */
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

} // namespace game
