#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require

// 16x16 threads per workgroup
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

struct Vertex
{
    vec3 position;
    vec3 normal;
    vec4 tangent;
    vec2 uv;
    vec3 color;
};

// buffer device addresses of working set
layout(buffer_reference, scalar) buffer VertexBuffer { Vertex v[]; };
layout(buffer_reference, scalar) buffer HeightBuffer { float h[]; };

layout(push_constant) uniform PushConstants
{
    VertexBuffer vertices;
    HeightBuffer heights;
    uint  verticesPerSide;
    float triangleSize;
    float noiseScale;
    float amplitude;
    float uvWorldSize;
    int   octaves;
    float lacunarity;
    float gain;

    // erosion (offset 48)
    uint  dropletOffset;
    uint  dropletCount;
    uint  seed;
    int   lifetime;
    int   brushRadius;
    float inertia;
    float capacityFactor;
    float minCapacity;
    float erodeSpeed;
    float depositSpeed;
    float evaporateSpeed;
    float gravity;
    float initialWater;
    float initialSpeed;
} pc;

float H(ivec2 p)
{
    p = clamp(p, ivec2(0), ivec2(int(pc.verticesPerSide) - 1));
    return pc.heights.h[uint(p.x) * pc.verticesPerSide + uint(p.y)];
}

void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    if (id.x >= pc.verticesPerSide || id.y >= pc.verticesPerSide) return;

    ivec2 p  = ivec2(id);
    int   n  = int(pc.verticesPerSide) - 1;
    float t  = pc.triangleSize;
    float px = float(id.x) * t;
    float pz = float(id.y) * t;

    // neighbor grid coords
    int xl = max(p.x - 1, 0), xr = min(p.x + 1, n);
    int zl = max(p.y - 1, 0), zr = min(p.y + 1, n);

    // slope
    float slopeX = (H(ivec2(xr, p.y)) - H(ivec2(xl, p.y))) / (float(xr - xl) * t);
    float slopeZ = (H(ivec2(p.x, zr)) - H(ivec2(p.x, zl))) / (float(zr - zl) * t);

    uint index = id.x * pc.verticesPerSide + id.y;
    float h = pc.heights.h[index];

    Vertex vert;
    vert.position = vec3(px, h, pz);
    vert.normal   = normalize(vec3(-slopeX, 1.0, -slopeZ));
    vert.tangent  = vec4(normalize(vec3(1.0, slopeX, 0.0)), -1.0);
    vert.uv       = vec2(px, pz) / pc.uvWorldSize;
    vert.color    = vec3(1.0);
    pc.vertices.v[index] = vert;
}