#version 460
#extension GL_EXT_scalar_block_layout : require

// declare vertex struct that comprises vertex ssbo
struct Vertex 
{
    vec3 position;
    vec3 normal;
    vec4 tangent;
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
    uint transformIndex;
    uint diffuseTextureIndex;
    uint normalTextureIndex;
    uint roughnessTextureIndex;
} pc;

layout (location = 0) out vec3 outWorldPos;
layout (location = 1) out vec3 outNormal;
layout (location = 2) out vec4 outTangent;
layout (location = 3) out vec2 outUv;
layout (location = 4) out vec3 outColor;
layout (location = 5) out vec3 outCamPos;

void main()
{
    Vertex v = vertices[gl_VertexIndex];
    mat4 t = transforms[pc.transformIndex];

    gl_Position = proj * view * t * vec4(v.position, 1.0);

    mat3x3 normalMatrix = transpose(inverse(mat3(t)));
    outWorldPos = (t * vec4(v.position, 1.0)).xyz;
    outNormal   = normalize(normalMatrix * v.normal);
    outTangent  = vec4(normalize(mat3x3(t) * v.tangent.xyz), v.tangent.w);
    outColor = v.color;
    outUv = v.uv;
    outCamPos = -transpose(mat3(view)) * view[3].xyz; // TODO: pass position instead
}