#pragma once

#include <string>
#include <vector>
#include <optional>
#include <algorithm>

#include "vulkan/vulkan.h"

class Instance;

/*
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
public:
	void Init(Instance& instance);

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

	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

	void selectPhysicalDevice(VkInstance instance);
	void createLogicalDevice();
};