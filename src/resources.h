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
constexpr uint32_t kMaxLods = 4;
constexpr uint32_t INVALID_MESH = 0xFFFFFFFFu;
struct GPUMesh
{
	VkDeviceAddress vertexBuffer;
	VkDeviceAddress indexBuffer; // unused (old system)
	glm::vec3 boundsCenter;
	float boundsRadius; // 0 is signal to never cull
	uint32_t lodFirstIndex[kMaxLods]; // offset of each level in global index buffer
	uint32_t lodIndexCount[kMaxLods];
	float lodError[kMaxLods]; // simplification error in mesh units (lod 0 = 0)
	uint32_t  lodCount;
	uint32_t  _pad;
};
static_assert(sizeof(GPUMesh) == 88);

constexpr uint32_t MATERIAL_TERRAIN = 1u;
struct GPUMaterial
{
	uint32_t diffuseTexture = -1;
	uint32_t normalTexture = -1;
	uint32_t roughnessTexture = -1;
	uint32_t flags = 0;
};
static_assert(sizeof(GPUMaterial) == 16);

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
};