#pragma once

#include <vector>
#include <string>
#include <optional>
#include <algorithm>

#include "vulkan/vulkan.h"

/*
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
	struct QueueFamilyIndices
	{
		std::optional<uint32_t> graphics;
		std::optional<uint32_t> present;
		std::optional<uint32_t> compute;
		std::optional<uint32_t> transfer;
	};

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


private:
	VkInstance m_instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
	std::vector<std::string> m_supportedInstanceExtensions;

	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

public:
	void Init() 
	{ 
		createInstance();
		selectPhysicalDevice();
		createLogicalDevice();
	}

private:
	void createInstance();
	void selectPhysicalDevice();
	void createLogicalDevice();

	static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
		VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
		const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);
};