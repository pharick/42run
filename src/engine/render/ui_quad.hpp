#pragma once

#include "engine/math/vec.hpp"

#include <cstdint>

namespace engine {

/** Where a UiQuad's edge comes from. ui.frag reads it as an int, so the order is part of it. */
enum class UiSource : std::uint8_t {
    Shape,   // the rectangle's own distance: radius, cuts, outline
    Glyph,   // the font atlas' distance inside `cell`
    Picture, // the shape's edge, filled from the picture atlas inside `cell`
};

/** One rectangle of the interface, in canvas units, origin bottom-left. */
struct UiQuad {
    math::Vec2 origin;       // bottom-left corner
    math::Vec2 size;         // width and height
    math::Vec4 fill;         // rgba at the left edge, straight alpha; a picture's tint
    math::Vec4 fillRight;    // rgba at the right edge
    math::Vec4 border;       // rgba of the outline
    float borderWidth{0.0F}; // canvas units, inside the edge
    float radius{0.0F};      // canvas units, every corner
    /** The 45 degree cut of each corner: top left, top right, bottom right, bottom left. */
    math::Vec4 cut;                   // canvas units
    UiSource source{UiSource::Shape}; // where the edge comes from
    /** The cell in the source's texture, in texture coordinates: x, y, width, height. */
    math::Vec4 cell{math::Vec4(0.0F, 0.0F, 0.0F, 0.0F)};
    float weight{0.0F}; // a glyph's, atlas texels; positive is bolder
};

} // namespace engine
