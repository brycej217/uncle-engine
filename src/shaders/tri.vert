#version 460
#extension GL_EXT_scalar_block_layout : require

// declare vertex struct that comprises vertex ssbo
struct Vertex 
{
    vec3 position;
    vec3 normal;
    vec3 tangent;
    vec2 uv;
    vec3 color;
};

layout(set = 0, binding = 0, scalar) readonly buffer VertexBuffer 
{
    Vertex vertices[];
};

layout(set = 0, binding = 2) uniform UniformBuffer
{
    mat4 view;
    mat4 proj;
};

layout(set = 0, binding = 3) readonly buffer TransformBuffer
{
    mat4 transforms[];
};

layout(push_constant) uniform PushConstants
{
    uint textureIndex;
    uint transformIndex;
} pc;

layout (location = 0) out vec3 outNormal;
layout (location = 1) out vec2 outUv;
layout (location = 2) out vec3 outColor;

void main()
{
    Vertex v = vertices[gl_VertexIndex];
    mat4 t = transforms[pc.transformIndex];

    gl_Position = proj * view * t * vec4(v.position, 1.0);
    outNormal = v.normal;
    outColor = v.color;
    outUv = v.uv;
}