#pragma once

#include <string>
#include <vector>
#include <optional>
#include <algorithm>

#include "vulkan/vulkan.h"

class Instance;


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
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
private:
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

public:
	void Init(const Instance& instance);

	const VkDevice& vk() const { return m_device; }
	const SurfaceInfo& GetSurfaceInfo() const { return m_surfaceInfo; }

private:
	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;
	SurfaceInfo m_surfaceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

	void selectPhysicalDevice(const Instance& instance);
	void createLogicalDevice();
};