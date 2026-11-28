#pragma once 

#include <string>
#include <vector>
#include <array>
#include <optional>
#include <algorithm>
#include <memory>

#include "image.h"
#include "vulkan/vulkan.h"
#include "glm/glm.hpp"
#include <tiny_gltf.h>

class BufferResource;
class ImageResource;

// RENDERING STRUCTS
// Vertex struct
struct Vertex
{
	glm::vec3 position{ 0.0, 0.0, 0.0 };
	glm::vec3 normal{0.0, 0.0, 0.0};
	glm::vec4 tangent{ 0.0, 0.0, 0.0, 1.0 };
	glm::vec2 uv{ 0.0, 0.0 };
	glm::vec3 color{ 1.0, 1.0, 1.0 };
};
static_assert(sizeof(Vertex) == 60);

// Uniform per-draw data
struct FrameUniforms
{
	glm::mat4 view;
	glm::mat4 proj;
	glm::vec3 cameraPos;
	float time;
	uint32_t envTexture; // bindless texture slot
	float envMaxLod; // miplevels - 1
	float envIntensity = 1.0f;
	float exposure = 1.0f;
	glm::mat4 lightViewProj; // for shadowmapping
	glm::vec3 sunDir = glm::normalize(glm::vec3(-0.6f, -0.35f, -0.4f));
	float shadowNormalOffset = 0.3f;
	glm::vec3 sunColor = glm::vec3(1.0f, 0.95f, 0.85f) * 3.0f; // intensity scale
	float shadowTexelSize = 1.0f / 4096.0f;
};
static_assert(sizeof(FrameUniforms) == 256);

// Draw item (contains all information a renderer needs to render an object)
struct DrawItem
{
	// VkDrawIndexedIndirectCommand
	uint32_t indexCount;
	uint32_t firstInstance;
	uint32_t instanceCount;
	uint32_t firstIndex;
	int32_t vertexOffset;


	// material stuff MOVE TO MATERIAL STRUCT
	uint32_t diffuseTextureIndex;
	uint32_t normalTextureIndex;
	uint32_t roughnessTextureIndex;
};

/*
* Global bindings for a draw call
*/
struct DrawGlobals
{
	std::weak_ptr<BufferResource> vertexBuffer;
	std::weak_ptr<BufferResource> indexBuffer;
	std::weak_ptr<BufferResource> transformBuffer;
	std::weak_ptr<BufferResource> lightBuffer;
	std::vector<std::weak_ptr<ImageResource>> textures;
};

struct Light
{
	glm::vec3 worldPos;
	glm::vec3 color;
};

struct LightData
{
	glm::mat4x4 transform;
};

// VULKAN DEVICE QUERY STRUCTS
// Struct representing presence of queue families and their indices
struct QueueFamilyIndices
{
	std::optional<uint32_t> graphics;
	std::optional<uint32_t> present;
	std::optional<uint32_t> compute;
	std::optional<uint32_t> transfer;
};

// Struct encapsulating all queried physical device information
struct PhysicalDeviceInfo
{
	VkPhysicalDeviceProperties2 properties;
	VkPhysicalDeviceFeatures2 features;
	VkPhysicalDeviceVulkan12Features features12;
	VkPhysicalDeviceVulkan13Features features13;

	std::vector<VkExtensionProperties> supportedExtensions;
	QueueFamilyIndices queueFamilyIndices;

	VkPhysicalDeviceMemoryProperties memoryProperties;
	VkFormatProperties formatProperties;

	bool hasExtension(const char* name) const
	{
		return std::any_of(supportedExtensions.begin(), supportedExtensions.end(),
			[name](const VkExtensionProperties& extension)
			{
				return strcmp(extension.extensionName, name) == 0;
			});
	}
};

// Struct representing surface capability information
struct SurfaceInfo
{
	VkSurfaceCapabilitiesKHR capabilities;
	std::vector<VkSurfaceFormatKHR> formats;
	std::vector<VkPresentModeKHR> presentModes;

	// returns chosen VkSurfaceFormat if found otherwise returns a default
	VkSurfaceFormatKHR chooseFormat(VkFormat preferred, VkColorSpaceKHR preferredColorSpace)
	{
		for (auto& format : formats)
		{
			if (format.format == preferred && format.colorSpace == preferredColorSpace)
			{
				return format;
			}
		}

		return formats[0]; // if preferred format cannot be found fall back to default
	}

	VkPresentModeKHR choosePresentMode(VkPresentModeKHR mode)
	{
		for (auto& mode : presentModes)
		{
			if (mode == VK_PRESENT_MODE_MAILBOX_KHR)
			{
				return mode;
			}
		}
		
		// if preferred mode cannot be found fall back on FIFO (guaranteed to be implemented)
		return VK_PRESENT_MODE_FIFO_KHR;
	}
};

// Struct encapsulating swapchain capability information
struct SwapchainInfo
{
	VkExtent2D extent;
	VkSurfaceFormatKHR surfaceFormat;
	VkPresentModeKHR presentMode;
	uint32_t imageCount;
};

// SCENE PARSING HELPER STRUCTS
// mesh definitions for storing and uploads
struct MeshRecord
{
	const std::string name;

	uint32_t indexCount; // num vertices
	int32_t vertexOffset; // offset in global vertex buffer
	uint32_t firstIndex; // offset in global index buffer

	std::vector<Vertex> vertices; // copy vectors for potential rt expansion
	std::vector<uint32_t> indices;

	uint32_t textureIndex; // to be replaced with material index
	uint32_t transformIndex; 

	void* imageData;
	ImageDesc imageDesc;
};

/*
* struct containing raw mesh data (transform, vertices, inidces, material/texture)
*/
enum class TextureType
{
	DIFFUSE,
	NORMAL,
	ROUGHNESS,
	HDR
};

struct TextureData
{
	TextureType type;
	void* image = nullptr;
	uint32_t texSize;
	uint32_t texWidth;
	uint32_t texHeight;
};

struct MeshData
{
	std::string name;
	glm::mat4x4 transform;
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
	std::vector<TextureData> textures;
};

// struct encapsulating all information required for retrieving data from gltf buffers
struct AttributeData
{
	const tinygltf::Accessor* accessor = nullptr;
	const tinygltf::BufferView* bufferView = nullptr;
	const tinygltf::Buffer* buffer = nullptr;

	const std::vector<unsigned char>& data() const { return buffer->data; }
	const bool empty() const { return accessor == nullptr; }
	std::size_t offset() const { return accessor->byteOffset + bufferView->byteOffset; }

	const unsigned char* at(size_t i) const 
	{
		const int stride = accessor->ByteStride(*bufferView);
		return buffer->data.data() + bufferView->byteOffset + accessor->byteOffset + i * static_cast<size_t>(stride);
	}
};

// imports
struct ImportedTexture
{
	TextureType type;
	std::vector<uint8_t> pixels;
	uint32_t texSize;
	uint32_t texWidth;
	uint32_t texHeight;
};

struct ImportedMaterial
{
	int diffuseTexture = -1;
	int normalTexture = -1;
	int roughnessTexture = -1;
};

struct ImportedMesh
{
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
};

struct ImportedPart
{
	uint32_t mesh;
	uint32_t material;
	glm::mat4x4 local;
};

struct ImportedModel
{
	std::vector<ImportedTexture> textures;
	std::vector<ImportedMaterial> materials;
	std::vector<ImportedMesh> meshes;
	std::vector<ImportedPart> parts;
};

struct ScatterAsset
{
	glm::mat4x4 local{ 1.0f };
	glm::vec4 slopeBand{ -1, -1, 2, 2 };
	glm::vec4 heightBand{ -1, -1, 2, 2 };
	uint32_t mesh = 0;
	uint32_t material = 0;
	uint32_t firstSlot = 0;
	uint32_t capacity = 0;
	float spacing = 4.0f;
	float density = 1.0f;
	float scaleMin = 0.8f;
	float scaleMax = 1.2f;
	float alignToNormal = 0.0f;
	float sink = 0.05f;
	uint32_t seed = 1;
	uint32_t orient = 0; // 0 = random, 1 = face outwards from slope
};
static_assert(sizeof(ScatterAsset) == 144);

struct PlacementPushConstants
{
	VkDeviceAddress heights; // heightfield buffer
	VkDeviceAddress assets; // asset rules
	VkDeviceAddress counts;
	VkDeviceAddress instances; // instance data (mesh, material)
	glm::vec2 terrainOrigin;
	float triangleSize;
	uint32_t verticesPerSide;
	float maxHeight;
	uint32_t asset;
	uint32_t gridSize;
	uint32_t localMode;
	glm::ivec2 cellOrigin;
	glm::vec2  cameraLocal;
};
static_assert(sizeof(PlacementPushConstants) == 80);

constexpr uint32_t kTerrainLayers = 5;
struct TerrainLayer { uint32_t albedo, normal, arm, packing; float tiling; };
struct TerrainMaterial { TerrainLayer layers[kTerrainLayers]; };

constexpr uint32_t kLayerRoughOnly = 1u;   // 3rd texture is a roughness map, not ARM
constexpr uint32_t kLayerNormalDX = 2u;