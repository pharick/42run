#version 410 core

layout(location = 0) in vec3 aPos; // clip space: Renderer's full-screen triangle

uniform mat4 uInverseViewProjectionMatrix; // clip space back to world space

out vec3 vRay; // view direction through this vertex, world space, not normalised

// World position of the clip-space point (`xy`, `z`): z -1 is the near plane, +1 the far plane.
vec3 unproject(vec2 xy, float z)
{
    vec4 world = uInverseViewProjectionMatrix * vec4(xy, z, 1.0);
    return world.xyz / world.w;
}

void main()
{
    // The same corner on the far and on the near plane: their difference is the direction the
    // camera looks through it. Left unnormalised on purpose: this difference is linear across
    // the triangle, a unit vector is not, so the fragment shader normalises.
    vRay = unproject(aPos.xy, 1.0) - unproject(aPos.xy, -1.0);

    // No matrix: the triangle is already in clip space. w = 1 on every vertex keeps the
    // interpolation of vRay plain linear; z = 1 is the far plane, behind everything.
    gl_Position = vec4(aPos.xy, 1.0, 1.0);
}
