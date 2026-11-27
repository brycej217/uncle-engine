#ifndef COMMON_GLSL
#define COMMON_GLSL

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require

const uint NO_TEXTURE = 0xFFFFFFFFu;

struct Vertex
{
    vec3 position;
    vec3 normal;
    vec4 tangent;
    vec2 uv;
    vec3 color;
};

layout(buffer_reference, scalar) readonly buffer Vertices { Vertex v[]; };
layout(buffer_reference, scalar) readonly buffer Indices { uint i[]; }; // unused: index buffer is bound

struct GPUMesh
{
    Vertices vertexBuffer; // 64-bit device address
    Indices indexBuffer; // 64-bit device address
    uint indexCount;
    uint _pad;
};

struct GPUMaterial
{
    uint diffuseTexture; // bindless index into textures[], or NO_TEXTURE
    uint normalTexture;
    uint roughnessTexture; // glTF metallicRoughness: G = roughness, B = metallic
};

struct GPUInstance
{
    mat4 transform; // world transform
    uint mesh; // index into meshes
    uint material; // index into materials
    uint _pad0;
    uint _pad1;
};

layout(buffer_reference, scalar) readonly buffer Meshes { GPUMesh m[]; };
layout(buffer_reference, scalar) readonly buffer Materials { GPUMaterial m[]; };
layout(buffer_reference, scalar) readonly buffer Instances { GPUInstance i[]; };

layout(buffer_reference, scalar) readonly buffer Frame
{
    mat4 view;
    mat4 proj;
    vec3 cameraPos;
    float time;
};

// graphics-only bindings
#ifndef COMMON_STRUCTS_ONLY

layout(push_constant, scalar) uniform PushConstants
{
    Meshes meshes;
    Materials materials;
    Instances instances;
    Frame frame;
} pc;

layout(set = 0, binding = 0) uniform sampler2D textures[];

#endif // COMMON_STRUCTS_ONLY

#endif // COMMON_GLSL