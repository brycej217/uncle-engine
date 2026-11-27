#version 460
#extension GL_GOOGLE_include_directive : require
#define COMMON_STRUCTS_ONLY
#include "common.glsl"

layout(local_size_x = 64) in;

struct DrawCmd 
{ 
    uint indexCount; 
    uint instanceCount; 
    uint firstIndex; 
    int vertexOffset; 
    uint firstInstance; 
};
layout(buffer_reference, scalar) buffer DrawCmds   { DrawCmd d[]; };
layout(buffer_reference, scalar) buffer VisibleOut { uint i[]; };

layout(push_constant, scalar) uniform CullPushConstants
{
    Meshes meshes; 
    Instances instances; 
    DrawCmds draws; 
    VisibleOut visible;
    vec4  planes[6];
    vec3  cameraPos;  
    float maxDistance; // <= 0: skip distance test
    uint  instanceCount; 
    uint planeMask; // bit i set = test plane i
} pc;

void main()
{
    uint id = gl_GlobalInvocationID.x;
    if (id >= pc.instanceCount) return;

    GPUInstance inst = pc.instances.i[id];
    if (inst.mesh == INVALID_MESH) return; // empty slot (for local scatter later)
    GPUMesh mesh = pc.meshes.m[inst.mesh];

    if (mesh.boundsRadius > 0.0)
    {
        vec3  center = (inst.transform * vec4(mesh.boundsCenter, 1.0)).xyz;
        mat3  m      = mat3(inst.transform);
        float scale  = sqrt(max(max(dot(m[0], m[0]), dot(m[1], m[1])), dot(m[2], m[2])));
        float radius = mesh.boundsRadius * scale;

        if (pc.maxDistance > 0.0 && length(center - pc.cameraPos) - radius > pc.maxDistance) return; // distance cull
        for (int p = 0; p < 6; ++p)
            if ((pc.planeMask & (1u << p)) != 0u &&
                dot(pc.planes[p].xyz, center) + pc.planes[p].w < -radius) return;
    }

    // append to this mesh's draw; its range of the visible list starts at firstInstance
    uint slot = atomicAdd(pc.draws.d[inst.mesh].instanceCount, 1u);
    pc.visible.i[pc.draws.d[inst.mesh].firstInstance + slot] = id; // append instance id to visible list at this mesh's static range in visible list
}