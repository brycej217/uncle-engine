// scatter_common.glsl: shared by the density pass and the point pass
#ifndef SCATTER_COMMON_GLSL
#define SCATTER_COMMON_GLSL

#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require // unsized descriptor arrays

struct ScatterPoint
{
    vec3 position;
    uint asset;
};

struct ScatterAsset
{
    mat4  local;
    vec4  slopeBand;
    vec4  heightBand;
    uint  mesh;
    uint  material;
    uint  firstSlot;
    uint  capacity;
    float spacing; // metres between point cells
    float density; // multiplies the density map
    float scaleMin;
    float scaleMax;
    float alignToNormal;
    float sink;
    uint  seed;
    uint  orient;
};

layout(buffer_reference, scalar) readonly buffer Assets { ScatterAsset a[]; };

layout(set = 0, binding = 0, rgba32f) uniform readonly image2D terrainMap;

uint pcg(uint v)
{
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

float rnd(uint h) { return float(h) * (1.0 / 4294967296.0); }

// ramp
float band(float x, vec4 b) { return smoothstep(b.x, b.y, x) * (1.0 - smoothstep(b.z, b.w, x)); }

// 2D Perlin
vec2 Gradient(ivec2 c, uint seed)
{
    float a = 6.2831853 * rnd(pcg(uint(c.x) ^ pcg(uint(c.y) ^ pcg(seed))));
    return vec2(cos(a), sin(a));
}

float Perlin01(vec2 p, uint seed)
{
    ivec2 i = ivec2(floor(p));
    vec2  f = p - vec2(i);
    vec2  u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0); // quintic fade

    float n00 = dot(Gradient(i, seed), f);
    float n10 = dot(Gradient(i + ivec2(1, 0), seed), f - vec2(1, 0));
    float n01 = dot(Gradient(i + ivec2(0, 1), seed), f - vec2(0, 1));
    float n11 = dot(Gradient(i + ivec2(1, 1), seed), f - vec2(1, 1));

    float n = mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y);
    return clamp(n * 0.7071 + 0.5, 0.0, 1.0);
}

#endif // SCATTER_COMMON_GLSL