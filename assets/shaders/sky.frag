#version 410 core

uniform vec3 uSkyZenith;  // linear rgb, straight up
uniform vec3 uSkyHorizon; // linear rgb, at eye level; the object pass fogs toward it
uniform vec3 uSkyGround;  // linear rgb, below the horizon
// The skyline's three masks (tools/skyline.py): r everything built, g the near row alone,
// b lit windows. Data, not color.
uniform sampler2D uSkyline;
uniform float uSkylineLights = 0.0; // 0 by day, 1 at night: how much the windows glow

in vec3 vRay; // view direction, world space, not normalised

// The off-screen target's two color textures: the scene, and the surface normals.
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

// Sine of the elevation at which the sky is all zenith color. The camera sees only about 19
// degrees above the horizon (0.32), so reaching the zenith at 1 would leave the visible sky
// almost all horizon color.
const float kZenithAt = 0.5;
// Sine of the angle below the horizon at which the haze is all ground color: about 9 degrees.
const float kGroundAt = 0.15;

// The skyline mask covers this much of the horizon, its middle straight down the track, and
// repeats round; and this much up from the horizon at its top row. Radians: 90 and 15 degrees.
const float kSkylineArc = 1.5707963;
const float kSkylineTop = 0.2617994;
// The share of the strip's height over which the skyline comes out of the haze at its feet:
// the scene's fog ends in the horizon color, so the buildings must begin in it too.
const float kSkylineHaze = 0.22;
// The far row is the horizon color this far on its way to the ground color, and never quite
// solid: air lies before it. The near row is the ground color, a little darker.
const float kSkylineFar = 0.5;
const float kSkylineFarCover = 0.85;
const float kSkylineNear = 0.8;
// A lit window, linear rgb: warm.
const vec3 kSkylineWindow = vec3(1.0, 0.78, 0.42);

void main()
{
    // The sine of the ray's elevation: 0 level, 1 straight up, -1 straight down.
    vec3 ray = normalize(vRay);
    float height = ray.y;

    // One of the two weights is always 0, and both are at the horizon, so the color is
    // continuous there without a branch.
    float up = smoothstep(0.0, kZenithAt, height);
    float down = smoothstep(0.0, kGroundAt, -height);

    vec3 color = mix(mix(uSkyHorizon, uSkyGround, down), uSkyZenith, up);

    // The skyline, read by where the ray points. Across: the angle round the vertical axis, 0
    // down the track (-z) and growing to the right, so the strip's middle is straight ahead;
    // fract() repeats it, and its two ends are equal. Above: the elevation over the strip's.
    float across = fract((atan(ray.x, -ray.z) / kSkylineArc) + 0.5);
    float above = asin(clamp(height, -1.0, 1.0)) / kSkylineTop;
    vec3 mask = texture(uSkyline, vec2(across, above)).rgb;
    // Nothing of it under the horizon or over the strip's top, and out of the haze from its feet.
    float shown = step(0.0, above) * step(above, 1.0) * smoothstep(0.0, kSkylineHaze, above);

    vec3 farRow = mix(uSkyHorizon, uSkyGround, kSkylineFar);
    vec3 nearRow = uSkyGround * kSkylineNear;
    color = mix(color, farRow, mask.r * kSkylineFarCover * shown);
    color = mix(color, nearRow, mask.g * shown);
    color += kSkylineWindow * (mask.b * uSkylineLights * shown);

    fragColor = vec4(color, 1.0);
    // No surface here: the zero vector, packed. The post pass draws no crease against it.
    fragNormal = vec4(0.5, 0.5, 0.5, 0.0);
}
