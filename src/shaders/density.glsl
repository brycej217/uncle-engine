#version 460
#extension GL_GOOGLE_include_directive : require
#include "scatter_common.glsl"

// one thread per terrain-map texel
layout(local_size_x = 16, local_size_y = 16) in;

layout(set = 0, binding = 1, r8) uniform writeonly image2D densityMaps[]; // one per asset

layout(push_constant, scalar) uniform DensityPushConstants
{
    Assets assets;
    uint asset;
    uint mapSize; // (= verticesPerSide)
    float triangleSize; // meters per texel
    float maxHeight; // heightBand is in height / maxHeight
    float noiseScale; // noise cells per meter
    float noiseAmount; // 0 = bands only, 1 = fully modulated by noise
} pc;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (any(greaterThanEqual(p, ivec2(pc.mapSize)))) return;

    ScatterAsset A = pc.assets.a[pc.asset];

    // terrain at this texel
    vec4 t = imageLoad(terrainMap, p);
    float h = t.r;
    vec3 n = t.gba;

    // rules: inside the slope and height bands
    float d = band(1.0 - n.y, A.slopeBand) * band(h / pc.maxHeight, A.heightBand);

    // noise modulation
    float noise = Perlin01(vec2(p) * pc.triangleSize * pc.noiseScale, A.seed);
    d *= mix(1.0, noise, pc.noiseAmount);

    imageStore(densityMaps[pc.asset], p, vec4(d)); // R8_UNORM
}