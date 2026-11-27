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

uint pcg(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

vec2 randomGradient2(vec2 cell)
{
    ivec2 c = ivec2(cell);
    uint h = pcg(uint(c.x) ^ pcg(uint(c.y)));
    float angle = float(h) * (6.28318530718 / 4294967296.0);
    return vec2(cos(angle), sin(angle));
}

// quintic easing used by improved perlin noise
float ease(float t)
{
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

float perlin(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = p - cell;

    float d00 = dot(randomGradient2(cell), f);
    float d10 = dot(randomGradient2(cell + vec2(1.0, 0.0)), f - vec2(1.0, 0.0));
    float d01 = dot(randomGradient2(cell + vec2(0.0, 1.0)), f - vec2(0.0, 1.0));
    float d11 = dot(randomGradient2(cell + vec2(1.0, 1.0)), f - vec2(1.0, 1.0));

    vec2 e = vec2(ease(f.x), ease(f.y));
    return mix(mix(d00, d10, e.x), mix(d01, d11, e.x), e.y);
}

float ridged(vec2 p)
{
    float sum = 0.0;
    float amplitude = 0.5;
    float frequency = 1.0;
    float weight = 1.0;

    for (int i = 0; i < pc.octaves; ++i)
    {
        vec2 offset = vec2(17.3, 31.7) * float(i);
        float n = max(0.0, 1.0 - abs(perlin(p * frequency + offset) * 1.4)); // ~[0,1], peaks at noise zero-crossings
        n *= n;                      // sharpen the crease into a ridge
        n *= weight;                 // later octaves only show up on existing ridges
        weight = clamp(n * 2.0, 0.0, 1.0);

        sum += n * amplitude;
        frequency *= pc.lacunarity;
        amplitude *= pc.gain;
    }
    return sum; // roughly [0, 1]
}

float height(vec2 xz)
{
    vec2  p    = xz * pc.noiseScale;
    float n    = ridged(p); 
    float mask = perlin(p * 0.35 + vec2(91.7, 57.3)) * 0.5 + 0.5; 
    mask       = smoothstep(0.35, 0.75, mask);
    return (0.08 + 0.92 * mask) * n * pc.amplitude;
}

void main()
{
    uvec2 id = gl_GlobalInvocationID.xy;
    if (id.x >= pc.verticesPerSide || id.y >= pc.verticesPerSide) return;

    float px = float(id.x) * pc.triangleSize;
    float pz = float(id.y) * pc.triangleSize;

    uint index = id.x * pc.verticesPerSide + id.y;
    pc.heights.h[index] = height(vec2(px, pz));
}
