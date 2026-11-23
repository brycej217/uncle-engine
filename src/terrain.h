#pragma once
#include <cstdint>

namespace terrain
{
    inline constexpr float    kSize = 1000.0f;
    inline constexpr uint32_t kResolution = 2000;
    inline constexpr uint32_t kVerticesPerSide = kResolution + 1;
    inline constexpr float    kTriangleSize = kSize / kResolution;
    inline constexpr float    kNoiseScale = 0.02f;
    inline constexpr float    kAmplitude = 40.0f;
    inline constexpr float    kUvWorldSize = 15.0f;
    inline constexpr int32_t  kOctaves = 6;
    inline constexpr float    kLacunarity = 2.0f;
    inline constexpr float    kGain = 0.5f;
}

struct TerrainPushConstants
{
	VkDeviceAddress vertices;
	VkDeviceAddress heights;
	uint32_t verticesPerSide;
	float    triangleSize;
	float    noiseScale;
	float    amplitude;
	float    uvWorldSize;
	int32_t  octaves;
	float    lacunarity;
	float    gain;
};