#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

// fullscreen triangle with no vertex buffer with vkCmdDraw(cmd, 3, 1, 0, 0)
layout(location = 0) out vec3 outDir;

void main()
{
    // vertex 0,1,2 -> uv (0,0), (2,0), (0,2)
    vec2 uv  = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec2 ndc = uv * 2.0 - 1.0;

    // z = w = 1 -> depth 1.0, the far plane
    gl_Position = vec4(ndc, 1.0, 1.0);

    // unproject through rotation-only view
    mat4 viewRot = mat4(mat3(pc.frame.view));
    vec4 world = inverse(pc.frame.proj * viewRot) * vec4(ndc, 0.0, 1.0);
    outDir = world.xyz / world.w;
}
