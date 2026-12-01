#version 460
#extension GL_GOOGLE_include_directive : require
#define COMMON_STRUCTS_ONLY
#include "common.glsl"
#include "scatter_common.glsl"

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 1, r8) uniform readonly image2D densityMaps[];

layout(buffer_reference, scalar) writeonly buffer InstancesRW { GPUInstance i[]; };

layout(push_constant, scalar) uniform ScatterPushConstants
{
    Assets assets;
    InstancesRW instances;
    vec2 terrainOrigin; // world xz of texel (0, 0)
    vec2 cameraLocal; // camera xz relative to terrainOrigin
    ivec2 cellOrigin; // world cell of thread (0, 0)
    float triangleSize;
    uint mapSize;
    uint asset;
    uint gridSize; // window cells per side
} pc;

const float JITTER = 0.8; // how far a point may jitter within its cell

float H(ivec2 c)
{
    c = clamp(c, ivec2(0), ivec2(int(pc.mapSize) - 1));
    return imageLoad(terrainMap, c).r;
}

// height on the rendered triangles (must sample this way as image load doesn't have this functionality)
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

mat4 makeTRS(vec3 pos, vec3 up, float yaw, float s)
{
    vec3 heading = vec3(sin(yaw), 0.0, cos(yaw));
    vec3 right = normalize(cross(up, heading));
    vec3 forward = cross(right, up);
    return mat4(vec4(right * s, 0.0), vec4(up * s, 0.0), vec4(forward * s, 0.0), vec4(pos, 1.0));
}

void WriteEmpty(uint slot)
{
    pc.instances.i[slot] = GPUInstance(mat4(1.0), INVALID_MESH, 0u, 0u, 0u);
}

void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    if (any(greaterThanEqual(id, uvec2(pc.gridSize)))) return;

    ScatterAsset A = pc.assets.a[pc.asset];
    uint slot = A.firstSlot + id.y * pc.gridSize + id.x; // we reserved an instance slot for each potential point in an asset's grid

    // 1. world cell
    ivec2 cell = ivec2(id) + pc.cellOrigin;
    if (any(lessThan(cell, ivec2(0)))) { WriteEmpty(slot); return; }

    uvec2 c = uvec2(cell);
    uint h = pcg(c.x ^ pcg(c.y ^ pcg(A.seed)));

    // 2. jitter inside the cell
    vec2 jitter = vec2(rnd(h), rnd(pcg(h))) - 0.5;
    vec2 local = (vec2(cell) + 0.5 + JITTER * jitter) * A.spacing; // meters from the terrain corner
    vec2 g = local / pc.triangleSize; // texel units

    bool offTerrain = any(greaterThan(g, vec2(pc.mapSize - 1u)));
    bool outOfRange = distance(local, pc.cameraLocal) > A.range; // circle around camera
    if (offTerrain || outOfRange) { WriteEmpty(slot); return; }

    // 3. test density map at point and check if it passes threshold
    ivec2 texel = ivec2(round(g));
    float d = imageLoad(densityMaps[pc.asset], texel).r;
    if (d <= rnd(pcg(h ^ 0x9E3779B9u))) { WriteEmpty(slot); return; }

    // 4. transform
    float y = sampleHeight(g);
    vec3  n = imageLoad(terrainMap, texel).gba;
    float s = mix(A.scaleMin, A.scaleMax, rnd(pcg(h + 1u)));
    float yaw = 6.2831853 * rnd(pcg(h + 2u));
    vec3  up = normalize(mix(vec3(0.0, 1.0, 0.0), n, A.alignToNormal));

    vec3 ground = vec3(local.x + pc.terrainOrigin.x, y, local.y + pc.terrainOrigin.y);
    mat4 trs = makeTRS(ground - vec3(0.0, A.sink * s, 0.0), up, yaw, s);

    // world = placement * part-local
    pc.instances.i[slot] = GPUInstance(trs * A.local, A.mesh, A.material, 0u, 0u);
}