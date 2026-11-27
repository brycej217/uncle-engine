#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_atomic_float : require

// Particle (droplet) hydraulic erosion
// 1 thread = 1 droplet; each thread runs the droplet's whole lifetime in a loop.
// Droplets write the shared heightfield concurrently -> float atomics.

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct Vertex
{
    vec3 position;
    vec3 normal;
    vec4 tangent;
    vec2 uv;
    vec3 color;
};

layout(buffer_reference, scalar) buffer VertexBuffer { Vertex v[]; };
layout(buffer_reference, scalar) buffer HeightBuffer { float h[]; };

// first 48 bytes identical to generate/build shaders; erosion params follow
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
    uint  dropletOffset;    // index of first droplet in this dispatch (changes per batch)
    uint  dropletCount;     // droplets in this dispatch
    uint  seed;
    int   lifetime;         // max steps per droplet
    int   brushRadius;      // erosion radius in cells
    float inertia;          // 0 = always straight downhill, 1 = never turns
    float capacityFactor;   // how much sediment water can carry
    float minCapacity;      // capacity floor so droplets on flat ground still erode a little
    float erodeSpeed;       // fraction of free capacity eroded per step
    float depositSpeed;     // fraction of excess sediment deposited per step
    float evaporateSpeed;   // fraction of water lost per step
    float gravity;
    float initialWater;
    float initialSpeed;
} pc;

// ---- helpers ----

uint pcg(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float rand01(inout uint state)
{
    state = pcg(state);
    return float(state) * (1.0 / 4294967296.0);
}

uint idx(ivec2 p)
{
    return uint(p.x) * pc.verticesPerSide + uint(p.y);   // x-major, same as generate/build
}

float H(ivec2 p)
{
    return pc.heights.h[idx(p)];
}

// bilinear height + gradient at continuous grid position (requires 0 <= pos < N-1)
// returns (dh/dx, dh/dz, height), gradient in world height units per cell
vec3 heightAndGradient(vec2 pos)
{
    ivec2 c = ivec2(pos);
    vec2  f = pos - vec2(c);

    float h00 = H(c);
    float h10 = H(c + ivec2(1, 0));
    float h01 = H(c + ivec2(0, 1));
    float h11 = H(c + ivec2(1, 1));

    float gx = (h10 - h00) * (1.0 - f.y) + (h11 - h01) * f.y;
    float gz = (h01 - h00) * (1.0 - f.x) + (h11 - h10) * f.x;
    float h  = mix(mix(h00, h10, f.x), mix(h01, h11, f.x), f.y);
    return vec3(gx, gz, h);
}

void addHeight(ivec2 p, float delta)
{
    atomicAdd(pc.heights.h[idx(p)], delta);
}

// spread amount over a cone-shaped brush of radius r cells (weights sum to 1)
void splat(ivec2 center, float amount, int r, float weightSum)
{
    int n = int(pc.verticesPerSide);
    for (int bx = -r; bx <= r; ++bx)
    {
        for (int bz = -r; bz <= r; ++bz)
        {
            float w = max(0.0, float(r) - length(vec2(bx, bz)));
            ivec2 p = center + ivec2(bx, bz);
            if (w <= 0.0 || p.x < 0 || p.y < 0 || p.x >= n || p.y >= n) continue;
            addHeight(p, amount * w / weightSum);
        }
    }
}

const float kMaxStepFraction = 0.1;

void main()
{
    uint local = gl_GlobalInvocationID.x;
    if (local >= pc.dropletCount) return;

    uint  droplet = pc.dropletOffset + local;
    uint  rng = pcg(droplet ^ pcg(pc.seed));
    float maxCoord = float(pc.verticesPerSide - 1u);   // bilinear needs c+1 in range

    // spawn at random position
    vec2  pos = vec2(rand01(rng), rand01(rng)) * (maxCoord - 1.0);
    vec2  dir = vec2(0.0);
    float speed = pc.initialSpeed;
    float water = pc.initialWater;
    float sediment = 0.0;

    // brush weight normalization (cone falloff, same for every step)
    int   r = pc.brushRadius;
    float weightSum = 0.0;
    for (int bx = -r; bx <= r; ++bx)
        for (int bz = -r; bz <= r; ++bz)
            weightSum += max(0.0, float(r) - length(vec2(bx, bz)));

    for (int step = 0; step < pc.lifetime; ++step)
    {
        ivec2 node = ivec2(pos);
        vec3  hg = heightAndGradient(pos);

        // steer: blend previous direction with downhill direction
        float gLen = length(hg.xy);
        vec2 downhill = gLen > 1e-8 ? -hg.xy / gLen : vec2(0.0);
        dir = mix(downhill, dir, pc.inertia);
        float dLen = length(dir);
        if (dLen < 1e-8) break;                       // perfectly flat and no momentum
        dir /= dLen;

        // move one cell; die if leaving the map
        vec2 newPos = pos + dir;
        if (newPos.x < 0.0 || newPos.y < 0.0 || newPos.x >= maxCoord || newPos.y >= maxCoord) break;

        float newHeight = heightAndGradient(newPos).z;
        float dh = newHeight - hg.z;                  // < 0 going downhill (world units)

        // moving uphill = droplet is sitting in a pit: fill part of it, then the droplet dies
        // (letting it continue makes it oscillate across the pit forever: no friction -> no energy loss)
        if (dh > 0.0)
        {
            splat(node, min(dh * 0.5, sediment), r, weightSum);
            break;
        }

        // carrying capacity: faster, wetter, steeper -> carries more
        float slope = -dh / pc.triangleSize;          // rise/run, resolution independent
        float capacity = max(slope * speed * water * pc.capacityFactor, pc.minCapacity);

        if (sediment > capacity)
        {
            // too much sediment for current flow: drop a fraction of the excess
            float deposit = (sediment - capacity) * pc.depositSpeed;
            sediment -= deposit;
            splat(node, deposit, r, weightSum);
        }
        else
        {
            // erode, but only a fraction of the local height drop: thousands of droplets in flight
            // read the same (stale) heights, so each must take a small bite or together they overshoot
            // -> deeper pit -> bigger dh -> bigger bite -> runaway to +/- infinity
            float erode = min((capacity - sediment) * pc.erodeSpeed, -dh * kMaxStepFraction);
            splat(node, -erode, r, weightSum);
            sediment += erode;
        }

        // downhill (dh < 0) speeds up, uphill slows down
        speed = sqrt(max(0.0, speed * speed - dh * pc.gravity));
        water *= (1.0 - pc.evaporateSpeed);
        pos = newPos;
    }
}
