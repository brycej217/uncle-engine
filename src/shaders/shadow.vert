#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

// depth-only pass from the sun
void main()
{
    uint instanceId = pc.visible.i[gl_InstanceIndex];
    GPUInstance instance = pc.instances.i[instanceId];
    GPUMesh mesh = pc.meshes.m[instance.mesh];
    Vertex  v = mesh.vertexBuffer.v[gl_VertexIndex];

    gl_Position = pc.frame.lightViewProj * (instance.transform * vec4(v.position, 1.0));
}
