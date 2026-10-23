#version 410 core

uniform sampler2D uPalette;
uniform vec3 uLightDirection;

in vec3 vNormal;
in vec2 vUv;

out vec4 fragColor;

void main()
{
    vec3 baseColor = texture(uPalette, vUv).rgb;
    vec3 normal = normalize(vNormal);
    float lightIntensity = max(dot(normal, uLightDirection), 0.0);
    lightIntensity = lightIntensity < 0.25 ? 0.35 : (lightIntensity < 0.65 ? 0.7 : 1.0);
    vec3 color = baseColor * (0.38 + 0.62 * lightIntensity);
    fragColor = vec4(color, 1.0);
}
