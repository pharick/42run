#version 410 core

uniform sampler2D uScene; // the finished scene: sky, opaque and glass passes, linear rgb
uniform sampler2D uDepth; // the scene's depth buffer, 0 near to 1 far, not linear
// Each pixel's world normal, -1..1 packed into 0..1; the zero vector where there is no surface.
uniform sampler2D uNormal;

// PostSettings in engine/render/scene.hpp. The initialisers are its defaults, so the pass
// changes nothing until the renderer uploads other values.
uniform float uVignette = 0.0;        // 0 none, 1 corners black
uniform float uSaturation = 1.0;      // 0 gray, 1 unchanged
uniform float uContrast = 1.0;        // 1 unchanged, pivots on mid gray
uniform vec3 uTint = vec3(1.0);       // multiplied in last, linear rgb
uniform float uNear = 0.1;            // m, the camera's near plane: turns a depth into a distance
uniform float uFar = 100.0;           // m, the camera's far plane
uniform float uOutlineStart = 20.0;   // m from the eye, full line up to here
uniform float uOutlineEnd = 45.0;     // m from the eye, no line from here on
uniform float uOutlineStrength = 0.0; // both lines: 0 none, 1 full

in vec2 vUv; // 0..1 across the screen

out vec4 fragColor;

// How bright each channel looks to the eye (Rec. 709): the weights of a gray of equal lightness.
const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
const float kMidGray = 0.5;
// The vignette in uv distance from the center: none inside the first, full at the second, which
// is the distance of a corner, so strength 1 takes exactly the corners to black.
const float kVignetteInner = 0.3;
const float kVignetteOuter = 0.7071;
// The silhouette line: how sharply the depth bends at a pixel, as its second difference over
// the distance. No line up to the first, the full line from the second.
const float kOutlineThresholdMin = 0.02;
const float kOutlineThresholdMax = 0.06;
// The color of both lines, linear rgb.
const vec3 kOutlineColor = vec3(0.0310, 0.0878, 0.0839);
// A crease: how far a neighbour's normal is turned from this pixel's, as 1 - cos of the angle.
// No line up to the first, the full line from the second. An eight-sided coin or limb turns 45
// degrees from face to face (0.29) and must stay clean; a box turns 90 (1.0).
const float kCreaseMin = 0.45;
const float kCreaseMax = 0.85;
// The crease line against the silhouette line: lighter, since there are many more of them.
const float kCreaseStrength = 0.6;
// Under this length a stored normal is "no surface": the sky.
const float kNoSurface = 0.5;
const float kSmallest = 1.0e-6; // keeps normalize() away from the zero vector

// The distance from the eye, m, of what the pixel `at` shows: its depth taken back through the
// projection. A pixel off the screen reads as the one at the edge.
float viewZAt(ivec2 at)
{
    ivec2 last = textureSize(uDepth, 0) - 1;
    float depth = texelFetch(uDepth, clamp(at, ivec2(0), last), 0).r;
    float ndc = 2.0 * depth - 1.0;
    return (2.0 * uNear * uFar) / (uFar + uNear - ndc * (uFar - uNear));
}

// The world normal stored for the pixel `at`, unpacked; the zero vector where there is no
// surface. A pixel off the screen reads as the one at the edge.
vec3 normalAt(ivec2 at)
{
    ivec2 last = textureSize(uNormal, 0) - 1;
    return texelFetch(uNormal, clamp(at, ivec2(0), last), 0).rgb * 2.0 - 1.0;
}

// The silhouette line at the pixel `at`, 0 to 1, before its strength and its fade: where the
// depth bends. `nearest` is the nearest of the five distances read, m.
float depthEdge(ivec2 at, out float nearest)
{
    float center = viewZAt(at);
    float left = viewZAt(at + ivec2(-1, 0));
    float right = viewZAt(at + ivec2(1, 0));
    float below = viewZAt(at + ivec2(0, -1));
    float above = viewZAt(at + ivec2(0, 1));

    float bend = abs(left + right - 2.0 * center) + abs(below + above - 2.0 * center);
    nearest = min(center, min(left, min(right, min(below, above))));
    return smoothstep(kOutlineThresholdMin, kOutlineThresholdMax, bend / center);
}

// How far `other` is turned from `center`, 0 the same way to 2 opposite; 0 when either is no
// surface, where the depth line draws the edge.
float turn(vec3 center, vec3 other)
{
    float both = step(kNoSurface, length(center)) * step(kNoSurface, length(other));
    return both * (1.0 - dot(normalize(center + vec3(kSmallest)), normalize(other + vec3(kSmallest))));
}

// The crease between this pixel's face and the one `toward` it, 0 when there is none. Both
// faces must be at least two pixels wide there: the neighbour's normal must go on one pixel
// further, and this pixel's must be the one behind it too. Where two boxes meet flush, the
// side face between them wins a pixel here and there along the seam; such a one-pixel sliver
// is turned a full 90 degrees, and without this rule every seam of the floor gets a line
// that flickers as the camera moves.
float creaseToward(ivec2 at, ivec2 toward, vec3 center)
{
    float across = min(turn(center, normalAt(at + toward)), turn(center, normalAt(at + 2 * toward)));
    float own = 1.0 - smoothstep(0.0, kCreaseMin, turn(center, normalAt(at - toward)));
    return across * own;
}

// The crease line at the pixel `at`, 0 to 1, before its strength and its fade: where a face
// meets one turned away from it at the same distance, which the depth cannot see. The largest
// turn among the four directions.
float creaseEdge(ivec2 at)
{
    vec3 center = normalAt(at);
    float turned = max(max(creaseToward(at, ivec2(-1, 0), center), creaseToward(at, ivec2(1, 0), center)),
                       max(creaseToward(at, ivec2(0, -1), center), creaseToward(at, ivec2(0, 1), center)));
    return smoothstep(kCreaseMin, kCreaseMax, turned);
}

void main()
{
    vec3 color = texture(uScene, vUv).rgb;

    // The two lines. Both fade out with the distance of the nearest thing at the pixel.
    ivec2 at = ivec2(gl_FragCoord.xy);
    float nearest;
    float edge = depthEdge(at, nearest);
    float fade = 1.0 - smoothstep(uOutlineStart, uOutlineEnd, nearest);
    float outline = edge * uOutlineStrength * fade;
    float crease = creaseEdge(at) * kCreaseStrength * uOutlineStrength * fade;
    color = mix(color, kOutlineColor, max(outline, crease));

    // Saturation: toward or away from the gray of the same lightness.
    color = mix(vec3(dot(color, kLuma)), color, uSaturation);

    // Contrast: scale the distance from mid gray.
    color = (color - kMidGray) * uContrast + kMidGray;

    color *= uTint;

    // Vignette: 1 in the middle, falling to 0 at the corners, applied by its strength.
    float falloff = 1.0 - smoothstep(kVignetteInner, kVignetteOuter, distance(vUv, vec2(0.5)));
    color *= mix(1.0, falloff, uVignette);

    // The glass pass leaves alpha below 1 in the scene texture; the window gets an opaque pixel.
    fragColor = vec4(max(color, 0.0), 1.0);
}
