#version 410 core

layout(location = 0) in vec3 aPos; // Renderer's unit quad: 0..1 on x and y

uniform mat4 uProjectionMatrix; // interface canvas units to clip space
uniform vec4 uRect;             // canvas units: bottom-left corner in xy, size in zw
uniform vec4 uCell;             // the cell in the source's map: x, y, width, height

out vec2 vLocal;   // canvas units from the rectangle's centre
out float vAcross; // 0 at the left edge, 1 at the right
out vec2 vCell;    // texture coordinate in the source's map

void main()
{
    // The fragment shader measures in canvas units, not in the quad's 0..1, so a wide rectangle
    // keeps its corners, cuts and outline the same size as a narrow one.
    vLocal = (aPos.xy - 0.5) * uRect.zw;
    vAcross = aPos.x;
    vCell = uCell.xy + aPos.xy * uCell.zw;

    // The depth test is off for this pass, so z only has to be inside the clip volume.
    gl_Position = uProjectionMatrix * vec4(uRect.xy + aPos.xy * uRect.zw, 0.0, 1.0);
}
