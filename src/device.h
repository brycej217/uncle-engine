#pragma once

#include <vector>
#include <string>

#include "vulkan/vulkan.h"

/*
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
private:
	VkInstance instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
	std::vector<std::string> supportedInstanceExtensions;

public:
	void createInstance();

	static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
		VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
		const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);
};