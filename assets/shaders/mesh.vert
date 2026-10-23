#version 410 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

uniform mat4 uModelMatrix;
uniform mat4 uViewProjectionMatrix;
uniform mat4 uNormalMatrix;

out vec3 vNormal;
out vec2 vUv;

void main()
{
    gl_Position = uViewProjectionMatrix * (uModelMatrix * vec4(aPos, 1.0));
    vNormal = mat3(uNormalMatrix) * aNormal;
    vUv = aUv;
}
