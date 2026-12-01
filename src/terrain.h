#pragma once
#include <cstdint>
#include "structs.h"

namespace terrain
{
    ImportedModel BuildModel(); // forward declare

    // world extent and mesh density
    inline constexpr float kSize = 30000.0f;
    inline constexpr uint32_t kResolution = 1 << 12; // vertices in grid (4096)
    inline constexpr uint32_t kVerticesPerSide = kResolution + 1;
    inline constexpr float kTriangleSize = kSize / kResolution;

    // mountain shape
    inline constexpr float kMountainWidth = 3300.0f;
    inline constexpr float kNoiseScale = 1.0f / kMountainWidth;
    inline constexpr float kAmplitude = kMountainWidth * 0.36f;
    inline constexpr float kUvWorldSize = 6.0f;
    inline constexpr int32_t kOctaves = 8;
    inline constexpr float kLacunarity = 2.0f;
    inline constexpr float kGain = 0.5f;

    // erosion simulation parameters
    inline constexpr float kDropletTravel = kMountainWidth * 0.12f;
    inline constexpr float kBrushWorldRadius = 8.0f; 
    inline constexpr float kDropletsPerCell = 2.0f;

    // local droplet parameters
    inline constexpr int32_t  kDropletLifetime = int32_t(kDropletTravel / kTriangleSize);
    inline constexpr int32_t  kBrushRadius = std::max(2, int32_t(kBrushWorldRadius / kTriangleSize));
    inline constexpr uint32_t kDropletCount = uint32_t(kDropletsPerCell * kVerticesPerSide * kVerticesPerSide);
    inline constexpr uint32_t kDropletsPerDispatch = 65'536;

    // droplet simulation parameters
    inline constexpr float kInertia = 0.3f;
    inline constexpr float kCapacityFactor = 4.0f;
    inline constexpr float kMinCapacity = 0.01f;
    inline constexpr float kErodeSpeed = 0.3f;
    inline constexpr float kDepositSpeed = 0.1f;
    inline constexpr float kEvaporateSpeed = 0.01f;
    inline constexpr float kGravity = 4.0f;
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

    uint32_t dropletOffset;
    uint32_t dropletCount;
    uint32_t seed;
    int32_t  lifetime;
    int32_t  brushRadius;
    float    inertia;
    float    capacityFactor;
    float    minCapacity;
    float    erodeSpeed;
    float    depositSpeed;
    float    evaporateSpeed;
    float    gravity;
    float    initialWater;
    float    initialSpeed;
};