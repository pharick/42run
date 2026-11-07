#version 410 core

uniform sampler2D uPalette;
uniform sampler2D uEmissiveLightMask;  // palette layout; red 1 where the swatch is unlit
uniform vec3 uLightDirection;          // unit, world space, toward the light
uniform vec4 uPointLightPositions[64]; // xyz = world space position, w = radius
uniform vec3 uPointLightColors[64];    // linear rgb, intensity folded in
uniform int uPointLightCount;

in vec3 vNormal;
in vec2 vUv;
in float vBrightness;
in vec3 vWorldPos;

out vec4 fragColor;

// The toon ramp: three flat bands by n.l. Mirrored by engine::toonRamp in lighting.hpp.
const float kRampShadowBelow = 0.25;
const float kRampLitAbove = 0.65;
const float kRampShadow = 0.35;
const float kRampMid = 0.7;
const float kRampLit = 1.0;
// A lit surface keeps this share of its colour in full shadow; the ramp scales the rest.
const float kAmbient = 0.38;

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

void main()
{
    vec3 baseColor = texture(uPalette, vUv).rgb;
    float emissive = texture(uEmissiveLightMask, vUv).r;
    vec3 normal = normalize(vNormal);
    vec3 litColor = baseColor * (lighting(normal) * vBrightness + pointLighting(vWorldPos, normal));
    fragColor = vec4(mix(litColor, baseColor, emissive), 1.0);
}
