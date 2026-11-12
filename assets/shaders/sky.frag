#version 410 core

uniform vec3 uSkyZenith;  // linear rgb, straight up
uniform vec3 uSkyHorizon; // linear rgb, at eye level; the mesh pass fogs toward it
uniform vec3 uSkyGround;  // linear rgb, below the horizon

in vec3 vRay; // view direction, world space, not normalised

out vec4 fragColor;

// Sine of the elevation at which the sky is all zenith color. The camera sees only about 19
// degrees above the horizon (0.32), so reaching the zenith at 1 would leave the visible sky
// almost all horizon color.
const float kZenithAt = 0.5;
// Sine of the angle below the horizon at which the haze is all ground color: about 9 degrees.
const float kGroundAt = 0.15;

void main()
{
    // The sine of the ray's elevation: 0 level, 1 straight up, -1 straight down.
    float height = normalize(vRay).y;

    // One of the two weights is always 0, and both are at the horizon, so the color is
    // continuous there without a branch.
    float up = smoothstep(0.0, kZenithAt, height);
    float down = smoothstep(0.0, kGroundAt, -height);

    vec3 color = mix(mix(uSkyHorizon, uSkyGround, down), uSkyZenith, up);
    fragColor = vec4(color, 1.0);
}
