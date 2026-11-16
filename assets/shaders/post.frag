#version 410 core

uniform sampler2D uScene; // the finished scene: sky, opaque and glass passes, linear rgb
uniform sampler2D uDepth; // the scene's depth buffer, 0 near to 1 far, not linear

// PostSettings in engine/render/scene.hpp. The initialisers are its defaults, so the pass
// changes nothing until the renderer uploads other values.
uniform float uVignette = 0.0;        // 0 none, 1 corners black
uniform float uSaturation = 1.0;      // 0 gray, 1 unchanged
uniform float uContrast = 1.0;        // 1 unchanged, pivots on mid gray
uniform vec3 uTint = vec3(1.0);       // multiplied in last, linear rgb
uniform float uNear = 0.1;            // near plane distance for depth reconstruction
uniform float uFar = 100.0;           // far plane distance for depth reconstruction
uniform float uOutlineStart = 20.0;   // m from the eye, full line up to here
uniform float uOutlineEnd = 45.0;     // m from the eye, no line from here on
uniform float uOutlineStrength = 0.0; // multiplier for the outline effect, 0 disables it entirely

in vec2 vUv; // 0..1 across the screen

out vec4 fragColor;

// How bright each channel looks to the eye (Rec. 709): the weights of a gray of equal lightness.
const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
const float kMidGray = 0.5;
// The vignette in uv distance from the centre: none inside the first, full at the second, which
// is the distance of a corner, so strength 1 takes exactly the corners to black.
const float kVignetteInner = 0.3;
const float kVignetteOuter = 0.7071;
const float kOutlineThresholdMin = 0.02;
const float kOutlineThresholdMax = 0.06;
const vec3 kOutlineColor = vec3(0.0);

float calcViewZ(int coordX, int coordY)
{
    int clampedX = clamp(coordX, 0, textureSize(uDepth, 0).x - 1);
    int clampedY = clamp(coordY, 0, textureSize(uDepth, 0).y - 1);
    float depth = texelFetch(uDepth, ivec2(clampedX, clampedY), 0).r;
    float ndc = 2.0 * depth - 1.0;
    return (2.0 * uNear * uFar) / (uFar + uNear - ndc * (uFar - uNear));
}

void main()
{
    vec3 color = texture(uScene, vUv).rgb;

    vec2 pixelCoord = gl_FragCoord.xy;
    float zc = calcViewZ(int(pixelCoord.x), int(pixelCoord.y));
    float zl = calcViewZ(int(pixelCoord.x) - 1, int(pixelCoord.y));
    float zr = calcViewZ(int(pixelCoord.x) + 1, int(pixelCoord.y));
    float zu = calcViewZ(int(pixelCoord.x), int(pixelCoord.y) - 1);
    float zd = calcViewZ(int(pixelCoord.x), int(pixelCoord.y) + 1);

    float secondDiff = abs(zl + zr - 2.0 * zc) + abs(zu + zd - 2.0 * zc);
    float e = secondDiff / zc;
    float nearest = min(zc, min(zl, min(zr, min(zu, zd))));
    float fade = 1.0 - smoothstep(uOutlineStart, uOutlineEnd, nearest);
    float outline = smoothstep(kOutlineThresholdMin, kOutlineThresholdMax, e) * uOutlineStrength * fade;

    color = mix(color, kOutlineColor, outline);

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
