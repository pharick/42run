#version 410 core

uniform sampler2D uPalette;

in vec2 vUv;

out vec4 fragColor;

void main()
{
    vec3 color = texture(uPalette, vUv).rgb;
    fragColor = vec4(color, 1.0);
}
