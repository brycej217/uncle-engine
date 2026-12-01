#version 460
#extension GL_GOOGLE_include_directive : require
#include "scatter_common.glsl"

// one thread per point spacing cell
layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 1, r8) uniform readonly image2D densityMaps[];

layout(buffer_reference, scalar) writeonly buffer Points { ScatterPoint p[]; };
layout(buffer_reference, scalar) buffer Counter { uint count; };

layout(push_constant, scalar) uniform PointPushConstants
{
    Assets assets;
    Points points;
    Counter counter;
    vec2 terrainOrigin;   // world xz of texel (0, 0)
    float triangleSize;
    uint mapSize;
    uint asset;
    uint gridSize; // point cells per side = ceil(terrainSize / spacing)
    uint capacity; // points the buffer can hold
} pc;

const float JITTER = 0.8; // how far a point may jitter within its cell

float H(ivec2 c)
{
    c = clamp(c, ivec2(0), ivec2(int(pc.mapSize) - 1));
    return imageLoad(terrainMap, c).r;
}

// height on the rendered triangles
float sampleHeight(vec2 g)
{
    ivec2 c = ivec2(floor(g));
    vec2  f = g - vec2(c);

    float h00 = H(c);
    float h10 = H(c + ivec2(1, 0));
    float h01 = H(c + ivec2(0, 1));
    float h11 = H(c + ivec2(1, 1));

    if (f.x + f.y <= 1.0)
        return h00 + (h10 - h00) * f.x + (h01 - h00) * f.y;
    else
        return h11 + (h01 - h11) * (1.0 - f.x) + (h10 - h11) * (1.0 - f.y);
}

void main()
{
    uvec2 cell = gl_GlobalInvocationID.xy;
    if (any(greaterThanEqual(cell, uvec2(pc.gridSize)))) return;

    ScatterAsset A = pc.assets.a[pc.asset];

    // 1. jitter: a random offset inside the cell
    uint h = pcg(cell.x ^ pcg(cell.y ^ pcg(A.seed)));
    vec2 jitter = vec2(rnd(h), rnd(pcg(h))) - 0.5;
    vec2 local = (vec2(cell) + 0.5 + JITTER * jitter) * A.spacing; // metres from the terrain corner (world)
    vec2 g = local / pc.triangleSize; // texel units
    if (any(greaterThan(g, vec2(pc.mapSize - 1u)))) return; // past the terrain edge

    // 2. density where the point landed
    float d = imageLoad(densityMaps[pc.asset], ivec2(round(g))).r;

    // 3. random threshold based on value (0 to 1)
    if (d <= rnd(pcg(h ^ 0x9E3779B9u))) return;

    // 4. survivor: append
    uint i = atomicAdd(pc.counter.count, 1u); // get index in points buffer
    if (i >= pc.capacity) return; // count keeps growing, so reading it back shows how many were dropped

    vec3 world = vec3(local.x + pc.terrainOrigin.x, sampleHeight(g), local.y + pc.terrainOrigin.y);
    pc.points.p[i] = ScatterPoint(world, pc.asset);
}