#version 410 core

layout(location = 0) in vec3 aPos; // clip space: Renderer's full-screen triangle
layout(location = 2) in vec2 aUv;  // 0..2 across the triangle, so 0..1 across the screen

out vec2 vUv; // 0..1 across the screen, origin bottom-left

void main()
{
    vUv = aUv;

    // No matrix: the triangle is already in clip space. The depth test is off for this pass,
    // so z only has to be inside the clip volume.
    gl_Position = vec4(aPos.xy, 0.0, 1.0);
}
