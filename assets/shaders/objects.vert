#version 410 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

const int kMaxBrightnessZones = 16; // ObjectPass::kMaxBrightnessZones

uniform mat4 uModelMatrix;
uniform mat4 uViewProjectionMatrix;
uniform mat4 uNormalMatrix;
// (zStart, zEnd, value) per zone, world z in m
uniform vec3 uBrightnessZones[kMaxBrightnessZones];
uniform int uBrightnessZoneCount; // zones in use; 0 means brightness 1 everywhere

out vec3 vNormal;
out vec2 vUv;
out float vBrightness;
out vec3 vWorldPos;

const float kBrightnessBlend = 4.0; // m, total width of a zone edge (ObjectPass::kBrightnessBlend)

// 1 on the -z side of `edge`, 0 on the +z side, smooth across the kBrightnessBlend band.
float past(float edge, float x)
{
    const float halfWidth = kBrightnessBlend * 0.5;
    return 1.0 - smoothstep(edge - halfWidth, edge + halfWidth, x);
}

// Brightness at world `z`. Each zone is a soft box along z; adjacent zones share an edge, so
// their weights sum to 1 across it. Where no zone covers `z`, the remainder counts as full.
float brightnessAt(float z)
{
    float brightness = 0.0;
    float weightSum = 0.0;
    for (int i = 0; i < uBrightnessZoneCount; ++i) {
        float zStart = uBrightnessZones[i].x;
        float zEnd = uBrightnessZones[i].y;
        float value = uBrightnessZones[i].z;

        float weight = past(zEnd, z) - past(zStart, z);
        brightness += weight * value;
        weightSum += weight;
    }
    return brightness + (1.0 - weightSum);
}

void main()
{
    vec4 worldPos = uModelMatrix * vec4(aPos, 1.0);
    gl_Position = uViewProjectionMatrix * worldPos;
    vNormal = mat3(uNormalMatrix) * aNormal;
    vUv = aUv;
    vBrightness = brightnessAt(worldPos.z);
    vWorldPos = worldPos.xyz;
}
