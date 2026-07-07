#pragma once

#include <vector>
#include <string>
#include <optional>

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

	struct PhysicalDeviceProperties
	{
		VkPhysicalDeviceProperties2 properties;
		VkPhysicalDeviceMemoryProperties memoryProperties;
		VkFormatProperties formatProperties;
	};


private:
	VkInstance m_instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
	std::vector<std::string> m_supportedInstanceExtensions;

	VkPhysicalDevice m_gpu;
	QueueFamilyIndices m_queueFamilyIndices;
	PhysicalDeviceProperties m_physicalDeviceProperties;

public:
	void Init() 
	{ 
		createInstance();
		selectPhysicalDevice();
	}

private:
	void createInstance();
	void selectPhysicalDevice();

	static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
		VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
		const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);
};