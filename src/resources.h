#pragma once
#include "vulkan/vulkan.h"
#include "buffer.h"
#include "image.h"

#include <glm/glm.hpp>
#include <vector>

// a typed handle
template <typename T>
struct Handle
{
	uint32_t index;
};

// GPU SIDE RESOURCES
struct GPUMesh
{
	VkDeviceAddress vertexBuffer;
	VkDeviceAddress indexBuffer;
	uint32_t indexCount;
	uint32_t _pad;
};
static_assert(sizeof(GPUMesh) == 24);

struct GPUMaterial
{
	uint32_t diffuseTexture = -1;
	uint32_t normalTexture = -1;
	uint32_t roughnessTexture = -1;
};
static_assert(sizeof(GPUMaterial) == 12);

struct GPUTexture
{
	Image image;
};

// represents a renderable object
struct GPUInstance
{
	glm::mat4x4 transform;
	uint32_t mesh;
	uint32_t material;
	uint32_t _pad0, pad1;
};
static_assert(sizeof(GPUInstance) == 80);

// BACKINGS

struct GPUMeshBacking
{
	Buffer vertexBuffer;
	Buffer indexBuffer;
	glm::vec3 boundsCenter{ 0.0f }; // mesh local bounds
	float boundsRadius = 0.0f; // 0 = never cull
};