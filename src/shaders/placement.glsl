#version 460
#extension GL_GOOGLE_include_directive : require
#define COMMON_STRUCTS_ONLY
#include "common.glsl"

// one thread per candidate cell (jittered grid of size spacing)
layout(local_size_x = 8, local_size_y = 8) in;

// one placeable mesh + material and its rules
struct ScatterAsset
{
    mat4  local;
    vec4  slopeBand;
    vec4  heightBand;
    uint  mesh;
    uint  material;
    uint  firstSlot; // start of this asset's reserved range in the instance buffer
    uint  capacity; // size of reserved range
    float spacing; // meters between candidates
    float density; 
    float scaleMin;
    float scaleMax;
    float alignToNormal; // 0 upright, 1 follows terrain
    float sink; // fraction of scale pushed into the ground
    uint  seed;
    uint  _pad;
};

layout(buffer_reference, scalar) readonly buffer Heights { float h[]; };
layout(buffer_reference, scalar) readonly buffer Assets { ScatterAsset a[]; };
layout(buffer_reference, scalar) buffer Counters { uint c[]; };
layout(buffer_reference, scalar) writeonly buffer InstancesRW { GPUInstance  i[]; };

layout(push_constant, scalar) uniform PlacePushConstants
{
    Heights heights; 
    Assets assets;
    Counters counts; // one append counter per asset
    InstancesRW instances; // the global instance buffer
    vec2 terrainOrigin;
    float triangleSize; // world distance between heightfield vertices
    uint verticesPerSide;
    float maxHeight;
    uint asset; // which asset this dispatch places
    uint gridSize; // cells per side for this asset
    uint  _pad;
} pc;

uint pcg(uint v)
{
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

float rnd(uint h) { return float(h) * (1.0 / 4294967296.0); }

// 0 below a, ramps to 1 at b, 1 until c, ramps to 0 at d
float band(float x, vec4 b) { return smoothstep(b.x, b.y, x) * (1.0 - smoothstep(b.z, b.w, x)); }

float H(int x, int z)
{
    int n = int(pc.verticesPerSide);
    x = clamp(x, 0, n - 1);
    z = clamp(z, 0, n - 1);
    return pc.heights.h[x * n + z];
}

float sampleHeight(vec2 g)
{
    ivec2 c = ivec2(floor(g));
    vec2  f = g - vec2(c);
    return mix(mix(H(c.x, c.y),     H(c.x + 1, c.y),     f.x),
               mix(H(c.x, c.y + 1), H(c.x + 1, c.y + 1), f.x), f.y);
}

vec3 normalAt(vec2 g)
{
    ivec2 c = ivec2(round(g));
    float t  = pc.triangleSize;
    float dx = (H(c.x + 1, c.y) - H(c.x - 1, c.y)) / (2.0 * t);
    float dz = (H(c.x, c.y + 1) - H(c.x, c.y - 1)) / (2.0 * t);
    return normalize(vec3(-dx, 1.0, -dz));
}

mat4 makeTRS(vec3 pos, vec3 up, float yaw, float s)
{
    vec3 heading = vec3(sin(yaw), 0.0, cos(yaw));
    vec3 right   = normalize(cross(up, heading));
    vec3 forward = cross(right, up);
    return mat4(vec4(right * s, 0.0), vec4(up * s, 0.0), vec4(forward * s, 0.0), vec4(pos, 1.0));
}

void main()
{
    uvec2 cell = gl_GlobalInvocationID.xy;
    if (cell.x >= pc.gridSize || cell.y >= pc.gridSize) return;

    ScatterAsset A = pc.assets.a[pc.asset];

    // 1. candidate point: jittered inside its cell. Hash uses the asset seed
    uint h = pcg(cell.x ^ pcg(cell.y ^ pcg(A.seed)));
    vec2 jitter = vec2(rnd(h), rnd(pcg(h)));
    vec2 local  = (vec2(cell) + 0.1 + 0.8 * jitter) * A.spacing;

    float terrainSize = float(pc.verticesPerSide - 1u) * pc.triangleSize;
    if (any(greaterThanEqual(local, vec2(terrainSize)))) return;

    // 2. density from the terrain at this point
    vec2  g = local / pc.triangleSize;
    float y = sampleHeight(g);
    vec3  n = normalAt(g);
    float d = band(1.0 - n.y, A.slopeBand) * band(y / pc.maxHeight, A.heightBand) * A.density;

    // 3. spawn or not (density must beat threshold)
    if (d <= rnd(pcg(h ^ 0x9E3779B9u))) return;

    // 4. append into this asset's range
    uint i = atomicAdd(pc.counts.c[pc.asset], 1u);
    if (i >= A.capacity) return;

    // 5. place in world with a local transform
    float s = mix(A.scaleMin, A.scaleMax, rnd(pcg(h + 1u)));
    float yaw = 6.2831853 * rnd(pcg(h + 2u));
    vec3  up  = normalize(mix(vec3(0.0, 1.0, 0.0), n, A.alignToNormal));
    vec3  pos = vec3(local.x + pc.terrainOrigin.x, y - A.sink * s, local.y + pc.terrainOrigin.y);

    // world = placement * part-local (part offset applied in the placed object's space)
    pc.instances.i[A.firstSlot + i] = GPUInstance(makeTRS(pos, up, yaw, s) * A.local, A.mesh, A.material, 0u, 0u);
}
