#version 410 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

uniform mat4 uMvp;

out vec2 vUv;

void main()
{
    gl_Position = uMvp * vec4(aPos, 1.0);
    vUv = aUv;
}
