#version 410 core

const int kMaxPointLights = 64; // ObjectPass::kMaxPointLights

uniform sampler2D uPalette;
// Laid out like the palette, a swatch for a swatch. Red: 1 where the swatch is emissive and
// shows as painted, whatever the light. Green: the swatch's opacity.
uniform sampler2D uEmissiveLightMask;
uniform vec3 uLightDirection;                       // unit, world space, toward the light
uniform vec4 uPointLightPositions[kMaxPointLights]; // xyz = world space position, w = radius
uniform vec3 uPointLightColors[kMaxPointLights];    // linear rgb, intensity folded in
uniform int uPointLightCount;                       // point lights in the arrays above
uniform vec3 uCameraPosition;                       // world, m; the eye
uniform vec3 uFogColor;                             // the sky's horizon color
uniform float uFogStart;                            // m from the eye; no fog nearer
uniform float uFogEnd;                              // m from the eye; all fog farther

in vec3 vNormal;
in vec2 vUv;
in float vBrightness;
in vec3 vWorldPos;

// The off-screen target has two color textures (RenderTarget): the scene, and each pixel's
// surface normal, which the post pass draws its crease lines from.
layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec4 fragNormal;

// The toon ramp: three flat bands by n.l
const float kRampShadowBelow = 0.25;
const float kRampLitAbove = 0.65;
const float kRampShadow = 0.35;
const float kRampMid = 0.7;
const float kRampLit = 1.0;
// A lit surface keeps this share of its color in full shadow; the ramp scales the rest.
const float kAmbient = 0.38;
// Higher keeps a pane clear until a shallower view angle.
const float kGrazingExponent = 3.0;
// Alpha of glass seen edge-on; below 1 so a far pane never turns solid.
const float kAlphaCeiling = 0.85;
const float kSmallest = 1.0e-6; // keeps the fog's division away from zero

// The diffuse term `lambert` (n.l, 0 to 1) as one of the ramp's three bands.
float toonRamp(float lambert)
{
    if (lambert < kRampShadowBelow) {
        return kRampShadow;
    }
    if (lambert < kRampLitAbove) {
        return kRampMid;
    }
    return kRampLit;
}

// The light of every point light on a surface at world `position` with unit world normal
// `normal`: plain diffuse, falling to nothing at the light's radius.
vec3 pointLighting(vec3 position, vec3 normal)
{
    vec3 color = vec3(0.0);
    for (int i = 0; i < uPointLightCount; ++i) {
        vec3 lightPos = uPointLightPositions[i].xyz;
        float lightRadius = uPointLightPositions[i].w;
        vec3 lightColor = uPointLightColors[i];
        vec3 toLight = lightPos - position;
        float dist = length(toLight);
        if (dist < lightRadius) {
            vec3 lightDir = normalize(toLight);
            float lambert = max(dot(normal, lightDir), 0.0);
            float factor = 1.0 - dist / lightRadius;
            color += lightColor * lambert * factor * factor;
        }
    }
    return color;
}

// Brightness of a surface with unit world normal `normal`: ambient plus the ramped diffuse term.
float lighting(vec3 normal)
{
    float lambert = max(dot(normal, uLightDirection), 0.0);
    return kAmbient + (1.0 - kAmbient) * toonRamp(lambert);
}

// How much of a surface `dist` m from the eye shows through the fog: all of it up to
// uFogStart, none from uFogEnd on.
float visibility(float dist)
{
    float span = max(uFogEnd - uFogStart, kSmallest);
    return clamp((uFogEnd - dist) / span, 0.0, 1.0);
}

void main()
{
    vec3 baseColor = texture(uPalette, vUv).rgb;
    vec2 mask = texture(uEmissiveLightMask, vUv).rg;
    float emissive = mask.r;
    float opacity = mask.g;
    vec3 normal = normalize(vNormal);

    // The sun, scaled by the place's brightness, plus the lamps. An emissive swatch shows as
    // painted instead.
    vec3 litColor = baseColor * (lighting(normal) * vBrightness + pointLighting(vWorldPos, normal));
    vec3 surface = mix(litColor, baseColor, emissive);

    // The fog, last: lamps and screens fade with distance too.
    float visible = visibility(length(vWorldPos - uCameraPosition));
    vec3 color = mix(surface, uFogColor, 1.0 - visible);

    // Glass turns more opaque the more edge-on it is seen.
    vec3 viewDir = normalize(uCameraPosition - vWorldPos);
    float facing = max(dot(normal, viewDir), 0.0);
    float grazing = pow(1.0 - facing, kGrazingExponent);
    float alpha = mix(opacity, kAlphaCeiling, grazing);

    fragColor = vec4(color, alpha);
    // The unit world normal, -1..1 packed into 0..1. Alpha 0 on purpose: the glass draws are
    // blended by source alpha, so glass leaves the normal under it as it is, and the solid
    // draws, with blending off, write it whatever the alpha.
    fragNormal = vec4(normal * 0.5 + 0.5, 0.0);
}
