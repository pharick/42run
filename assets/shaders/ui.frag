#version 410 core

// What uSource holds: UiSource in engine/render/ui_quad.hpp.
const int kSourceShape = 0;   // the rectangle's own edge
const int kSourceGlyph = 1;   // the font map's distance
const int kSourcePicture = 2; // the rectangle's edge, filled from the picture map

// UiQuad in engine/render/ui_quad.hpp. Lengths are interface canvas units, colors are
// straight alpha.
uniform vec4 uRect;            // bottom-left corner in xy, size in zw
uniform vec4 uFillLeft;        // rgba at the left edge
uniform vec4 uFillRight;       // rgba at the right edge
uniform vec4 uBorder;          // rgba of the outline
uniform vec4 uCut;             // 45 degree cuts: top left, top right, bottom right, bottom left
uniform float uBorderWidth;    // inside the edge, 0 for no outline
uniform float uRadius;         // every corner, 0 for a sharp one
uniform float uPixel;          // canvas units per framebuffer pixel
uniform int uSource;           // one of kSource*
uniform vec4 uCell;            // the cell in the source's map: x, y, width, height
uniform float uSpread;         // texels the font map's distance reaches each way
uniform float uWeight;         // the glyph's weight; texels, positive is bolder
uniform sampler2D uFontMap;    // the font atlas: a distance to the glyph's edge in red
uniform sampler2D uPictureMap; // the picture atlas, rgb as painted

in vec2 vLocal;   // canvas units from the rectangle's center
in float vAcross; // 0 at the left edge, 1 at the right
in vec2 vCell;    // texture coordinate in the source's map

out vec4 fragColor;

const float kInvSqrt2 = 0.70710678; // a 45 degree line's normal has this in x and in y
const float kSmallest = 1.0e-6;     // keeps the two divisions away from zero

// Signed distance from `p` to the edge of the shape, canvas units: negative inside, 0 on the
// edge, positive outside. The shape is a box of half-size `halfSize` centered on the origin, its
// corners rounded by `radius`, with the corner of this quadrant sliced off `cut` along each side.
float shapeDistance(vec2 p, vec2 halfSize, float radius, float cut)
{
    // The rounded box: shrink the box by the radius, measure to that, give the radius back.
    vec2 q = abs(p) - halfSize + radius;
    float box = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;

    // The cut: the 45 degree line through the two points `cut` away from the corner. With a
    // cut of 0 it passes through the corner itself and takes nothing off.
    float slice = (abs(p.x) + abs(p.y) - (halfSize.x + halfSize.y - cut)) * kInvSqrt2;

    // Inside both: the intersection.
    return max(box, slice);
}

// How much of this pixel a shape covers, 0 to 1, from the signed distance `d` to its edge at the
// pixel's center: half at the edge, a ramp one pixel wide across it.
float coverage(float d)
{
    return clamp(0.5 - d / max(uPixel, kSmallest), 0.0, 1.0);
}

void main()
{
    // Half a pixel smaller than the quad, so the outer half of the ramp is not clipped away.
    vec2 halfSize = max(0.5 * uRect.zw - 0.5 * uPixel, 0.0);
    float shortest = min(halfSize.x, halfSize.y);

    // This quadrant's cut. Clamped with the radius to the short half-side, so opposite corners
    // never overlap and the pick does not show where the quadrants meet.
    float cutTop = vLocal.x < 0.0 ? uCut.x : uCut.y;
    float cutBottom = vLocal.x < 0.0 ? uCut.w : uCut.z;
    float cut = clamp(vLocal.y < 0.0 ? cutBottom : cutTop, 0.0, shortest);
    float radius = clamp(uRadius, 0.0, shortest);

    float d;
    if (uSource == kSourceGlyph) {
        // A glyph: the font map gives texels, and perTexel turns them into canvas units.
        float value = texture(uFontMap, vCell).r;
        float texels = (0.5 - value) * 2.0 * uSpread - uWeight;
        float perTexel = uRect.z / (uCell.z * textureSize(uFontMap, 0).x);
        d = texels * perTexel;
    } else {
        // A shape or a picture: the rectangle's own edge.
        d = shapeDistance(vLocal, halfSize, radius, cut);
    }

    float whole = coverage(d);                           // the shape
    float inside = coverage(d + max(uBorderWidth, 0.0)); // the shape without its outline
    float ring = whole - inside;                         // the outline alone

    // The fill covers `inside` of the pixel and the outline covers `ring`. Sum them weighted by
    // alpha, then divide the color back out, because the pass blends with straight alpha. A
    // plain mix of the two colors would tint the edge pixels with the border even at width 0.
    vec4 fill = mix(uFillLeft, uFillRight, vAcross);
    if (uSource == kSourcePicture) {
        // A picture: the texel as painted, tinted by the fill. White leaves it as it is.
        fill.rgb *= texture(uPictureMap, vCell).rgb;
    }
    float fillAlpha = fill.a * inside;
    float ringAlpha = uBorder.a * ring;
    float alpha = fillAlpha + ringAlpha;
    vec3 color = (fill.rgb * fillAlpha + uBorder.rgb * ringAlpha) / max(alpha, kSmallest);

    fragColor = vec4(color, alpha);
}
