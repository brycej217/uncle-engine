#pragma once 

#include <string>
#include <vector>
#include <array>
#include <optional>
#include <algorithm>

#include "vulkan/vulkan.h"
#include "glm/glm.hpp"

class Mesh;
class Texture;

/*
* Vertex struct
*/
struct Vertex
{
	glm::vec3 position;
	glm::vec3 color;
	glm::vec2 uv;

	static const std::array<VkVertexInputAttributeDescription, 3> getAttributes()
	{
		return 
		{ { // double brace: array wraps C-style array, need brace initialization for std::array and C-style array (2)
			{.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(Vertex, position)},
			{.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(Vertex, color)},
			{.location = 2, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(Vertex, uv)}
		} };
	}
};

/*
* Uniform per-draw data
*/
struct DrawUniforms
{
	glm::mat4 view;
	glm::mat4 proj;
};

/*
* Draw item (contains all information a renderer needs to render an object)
*/
struct DrawItem
{
	Mesh* mesh;
	Texture* texture;
};

/*
* Struct representing presence of queue families and their indices
*/
struct QueueFamilyIndices
{
	std::optional<uint32_t> graphics;
	std::optional<uint32_t> present;
	std::optional<uint32_t> compute;
	std::optional<uint32_t> transfer;
};

/*
* Struct encapsulating all queried physical device information
*/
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

/*
* Struct representing surface capability information
*/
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

/*
* Struct encapsulating swapchain capability information
*/
struct SwapchainInfo
{
	VkExtent2D extent;
	VkSurfaceFormatKHR surfaceFormat;
	VkPresentModeKHR presentMode;
	uint32_t imageCount;
};