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
    uint  firstSlot;     // start of this asset's reserved range in the instance buffer
    uint  capacity;      // size of reserved range
    float spacing;       // meters between candidates
    float density;
    float scaleMin;
    float scaleMax;
    float alignToNormal; // 0 upright, 1 follows terrain
    float sink;          // fraction of scale pushed into the ground
    uint  seed;
    uint  orient;        // 0 = random yaw, 1 = face outward from the slope
};

layout(buffer_reference, scalar) readonly  buffer Heights     { float        h[]; };
layout(buffer_reference, scalar) readonly  buffer Assets      { ScatterAsset a[]; };
layout(buffer_reference, scalar)           buffer Counters    { uint         c[]; };
layout(buffer_reference, scalar) writeonly buffer InstancesRW { GPUInstance  i[]; };

layout(push_constant, scalar) uniform PlacePushConstants
{
    Heights     heights;
    Assets      assets;
    Counters    counts;          // one append counter per asset (global mode only)
    InstancesRW instances;
    vec2        terrainOrigin;
    float       triangleSize;    // world distance between heightfield vertices
    uint        verticesPerSide;
    float       maxHeight;
    uint        asset;           // which asset this dispatch places
    uint        gridSize;        // cells per side for this dispatch
    uint        localMode;       // 0 = whole terrain, once (append); 1 = window around the camera, every frame
    ivec2       cellOrigin;      // world cell of thread (0,0): {0,0} globally, camera window locally
    vec2        cameraLocal;     // camera xz relative to terrainOrigin (local mode: edge fade centre)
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

// height exactly on the rendered terrain surface. The mesh splits each grid quad into two flat
// triangles, so interpolate within the triangle the point falls in (bilinear interpolation
// bulges away from those flat triangles, which makes small objects float or sink).
// Assumes the quad's diagonal runs from (x+1, z) to (x, z+1): must match terrain::BuildModel.
float sampleHeight(vec2 g)
{
    ivec2 c = ivec2(floor(g));
    vec2  f = g - vec2(c);

    float h00 = H(c.x,     c.y);
    float h10 = H(c.x + 1, c.y);
    float h01 = H(c.x,     c.y + 1);
    float h11 = H(c.x + 1, c.y + 1);

    if (f.x + f.y <= 1.0)
        return h00 + (h10 - h00) * f.x + (h01 - h00) * f.y;             // triangle (0,0) (1,0) (0,1)
    else
        return h11 + (h01 - h11) * (1.0 - f.x) + (h10 - h11) * (1.0 - f.y); // triangle (1,1) (0,1) (1,0)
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

mat4 FaceOutward(vec3 pos, vec3 n, float jitter, float s, float tilt, float sink)
{
    vec3 h = vec3(n.x, 0.0, n.z);
    h = dot(h, h) > 1e-6 ? normalize(h) : vec3(0, 0, 1);
    float c = cos(jitter), sn = sin(jitter);
    h = vec3(c * h.x - sn * h.z, 0.0, sn * h.x + c * h.z); // small random yaw so faces aren't uniform

    vec3 fwd   = normalize(mix(h, n, tilt)); // tilt back toward lying on the slope
    vec3 right = normalize(cross(vec3(0, 1, 0), fwd));
    vec3 up    = cross(fwd, right);

    pos -= fwd * sink * s; // push into the hillside

    return mat4(vec4(right * s, 0), vec4(up * s, 0), vec4(fwd * s, 0), vec4(pos, 1));
}

// local mode: a rejected cell still owns its slot, so mark it empty (culling skips INVALID_MESH)
void WriteEmpty(uint slot)
{
    pc.instances.i[slot] = GPUInstance(mat4(1.0), INVALID_MESH, 0u, 0u, 0u);
}

void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    if (id.x >= pc.gridSize || id.y >= pc.gridSize) return;

    ScatterAsset A = pc.assets.a[pc.asset];
    bool localMode = pc.localMode != 0u;

    // local mode: thread (x, y) owns one fixed slot and writes it every frame (instance or empty),
    // so no counters and no clearing are needed
    uint ownSlot = A.firstSlot + id.y * pc.gridSize + id.x;

    // 1. candidate point. The cell is in world terms, so a cell keeps the same hash (and the same
    //    rock) as the window slides with the camera
    ivec2 cell = ivec2(id) + pc.cellOrigin;
    if (any(lessThan(cell, ivec2(0)))) { if (localMode) WriteEmpty(ownSlot); return; }

    uvec2 c  = uvec2(cell);
    uint  h  = pcg(c.x ^ pcg(c.y ^ pcg(A.seed)));
    vec2 jitter = vec2(rnd(h), rnd(pcg(h)));
    vec2 local  = (vec2(cell) + 0.1 + 0.8 * jitter) * A.spacing;

    float terrainSize = float(pc.verticesPerSide - 1u) * pc.triangleSize;
    if (any(greaterThanEqual(local, vec2(terrainSize)))) { if (localMode) WriteEmpty(ownSlot); return; }

    // 2. density from the terrain at this point
    vec2  g = local / pc.triangleSize;
    float y = sampleHeight(g);
    vec3  n = normalAt(g);
    float d = band(1.0 - n.y, A.slopeBand) * band(y / pc.maxHeight, A.heightBand) * A.density;

    // 3. spawn or not (density must beat threshold)
    if (d <= rnd(pcg(h ^ 0x9E3779B9u))) { if (localMode) WriteEmpty(ownSlot); return; }

    // 4. scale
    float s = mix(A.scaleMin, A.scaleMax, rnd(pcg(h + 1u)));

    // local mode: hard cut at the radius. No size fade: scaling about the model's pivot also moved
    // sink and part offsets, so rim instances slid around as the camera moved.
    if (localMode)
    {
        // radius stays one cell inside the square window: the window is centred on the camera's
        // cell, not the camera, so a full half-window circle would poke past it and get cut off
        float r    = (0.5 * float(pc.gridSize) - 1.0) * A.spacing;
        float dist = length(local - pc.cameraLocal);
        if (dist > r) { WriteEmpty(ownSlot); return; }
    }

    // 5. slot: fixed in local mode, appended into this asset's range globally
    uint slot;
    if (localMode)
    {
        slot = ownSlot;
    }
    else
    {
        uint i = atomicAdd(pc.counts.c[pc.asset], 1u);
        if (i >= A.capacity) return;
        slot = A.firstSlot + i;
    }

    // 6. place in world with a local transform
    vec3 ground = vec3(local.x + pc.terrainOrigin.x, y, local.y + pc.terrainOrigin.y); // point on the terrain

    mat4 trs;
    if (A.orient == 1u)
    {
        // cliff faces: look downhill, ±17° random yaw, pushed into the hillside along the facing direction
        float yawJitter = (rnd(pcg(h + 2u)) - 0.5) * 0.6;
        trs = FaceOutward(ground, n, yawJitter, s, A.alignToNormal, A.sink);
    }
    else
    {
        // rocks/trees/pebbles: random yaw, partially aligned to the normal, sunk straight down
        float yaw = 6.2831853 * rnd(pcg(h + 2u));
        vec3  up  = normalize(mix(vec3(0.0, 1.0, 0.0), n, A.alignToNormal));
        trs = makeTRS(ground - vec3(0.0, A.sink * s, 0.0), up, yaw, s);
    }

    // world = placement * part-local (part offset applied in the placed object's space)
    pc.instances.i[slot] = GPUInstance(trs * A.local, A.mesh, A.material, 0u, 0u);
}