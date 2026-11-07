#version 410 core

uniform sampler2D uPalette;
uniform sampler2D uEmissiveLightMask; // palette layout; red 1 where the swatch is unlit
uniform vec3 uLightDirection;         // unit, world space, toward the light

in vec3 vNormal;
in vec2 vUv;
in float vBrightness;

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
    vec3 litColor = baseColor * lighting(normalize(vNormal)) * vBrightness;
    fragColor = vec4(mix(litColor, baseColor, emissive), 1.0);
}
