#version 410 core

uniform sampler2D uScene; // the finished scene: sky, opaque and glass passes, linear rgb

// PostSettings in renderer.hpp. The initialisers are its defaults, so the pass changes nothing
// until the renderer uploads other values.
uniform float uVignette = 0.0;   // 0 none, 1 corners black
uniform float uSaturation = 1.0; // 0 gray, 1 unchanged
uniform float uContrast = 1.0;   // 1 unchanged, pivots on mid gray
uniform vec3 uTint = vec3(1.0);  // multiplied in last, linear rgb

in vec2 vUv; // 0..1 across the screen

out vec4 fragColor;

// How bright each channel looks to the eye (Rec. 709): the weights of a gray of equal lightness.
const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
const float kMidGray = 0.5;
// The vignette in uv distance from the centre: none inside the first, full at the second, which
// is the distance of a corner, so strength 1 takes exactly the corners to black.
const float kVignetteInner = 0.3;
const float kVignetteOuter = 0.7071;

void main()
{
    vec3 color = texture(uScene, vUv).rgb;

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
