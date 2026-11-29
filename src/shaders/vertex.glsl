#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outTangent;
layout(location = 3) out vec2 outUv;
layout(location = 4) out vec3 outColor;
layout(location = 5) flat out uint outMaterial; // flat: one value per triangle, never interpolated

void main()
{
    // gl_InstanceIndex = firstInstance from vkCmdDrawIndexed
    uint instanceId = pc.visible.i[gl_InstanceIndex]; // pointer to actual visible instance from instance buffer
    GPUInstance instance = pc.instances.i[instanceId];
    GPUMesh mesh = pc.meshes.m[instance.mesh];
    Vertex v = mesh.vertexBuffer.v[gl_VertexIndex];

    vec4 worldPos = instance.transform * vec4(v.position, 1.0);

    // inverse-transpos
    mat3 model = mat3(instance.transform);
    mat3 normalMatrix = transpose(inverse(model));

    outWorldPos = worldPos.xyz;
    outNormal = normalize(normalMatrix * v.normal);
    outTangent = vec4(normalize(model * v.tangent.xyz), v.tangent.w); // tangents transform like positions
    outUv = v.uv;
    outColor = v.color;
    outMaterial = instance.material;

    gl_Position = pc.frame.proj * pc.frame.view * worldPos;
}