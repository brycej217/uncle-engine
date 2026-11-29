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
layout(buffer_reference, scalar) buffer DrawCmds { DrawCmd d[]; };
layout(buffer_reference, scalar) buffer VisibleOut { uint i[]; };

layout(push_constant, scalar) uniform CullPushConstants
{
    Meshes meshes; 
    Instances instances; 
    DrawCmds draws; 
    VisibleOut visible;
    vec4 planes[6];
    vec3 cameraPos;
    float maxDistance;
    uint instanceCount; 
    uint planeMask;
    vec3 lodDistances; // switch to lod 1, 2, 3 beyond these distances (metres)
    uint lodBias; // added to the chosen level (shadow pass uses 1)
} pc;

void main()
{
    uint id = gl_GlobalInvocationID.x;
    if (id >= pc.instanceCount) return;

    GPUInstance inst = pc.instances.i[id];
    if (inst.mesh == INVALID_MESH) return; // empty slot
    GPUMesh mesh = pc.meshes.m[inst.mesh];

    uint lod = 0u;
    if (mesh.boundsRadius > 0.0)
    {
        vec3 center = (inst.transform * vec4(mesh.boundsCenter, 1.0)).xyz;
        mat3 m = mat3(inst.transform);
        float scale = sqrt(max(max(dot(m[0], m[0]), dot(m[1], m[1])), dot(m[2], m[2]))); // get largest scale factor from scaling matrix
        float radius = mesh.boundsRadius * scale;
        float dist = length(center - pc.cameraPos); // distance from mesh to camera position

        if (pc.maxDistance > 0.0 && dist - radius > pc.maxDistance) return; // distance cull

        // frustum culling
        for (int p = 0; p < 6; ++p)
            if ((pc.planeMask & (1u << p)) != 0u &&
                dot(pc.planes[p].xyz, center) + pc.planes[p].w < -radius) return;

        float d = max(dist - radius, 0.0); // distance to the nearest point of the bounds

        if (d > pc.lodDistances.x) lod = 1u;
        if (d > pc.lodDistances.y) lod = 2u;
        if (d > pc.lodDistances.z) lod = 3u;

        lod = min(lod + pc.lodBias, mesh.lodCount - 1u);
    }

    // one draw command per (mesh, lod); its range of the visible list starts at firstInstance
    uint di = inst.mesh * MAX_LODS + lod; // draw call index corresponding to this mesh and its lod level
    uint slot = atomicAdd(pc.draws.d[di].instanceCount, 1u); // add an instance count to the indirect draw associated with this level
    pc.visible.i[pc.draws.d[di].firstInstance + slot] = id; // this command's first instance is a pointer to a visible instance
}