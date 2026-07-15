#pragma once

#include <string>
#include <vector>

#include <vulkan/vulkan.h>

struct GLFWwindow;

/*
* Class abstracting Vulkan instance
*/
class Instance
{
public:
	void Init(GLFWwindow* window);

	const VkInstance vk() const { return m_instance; }
	const VkSurfaceKHR GetSurface() const { return m_surface; }

private:
	GLFWwindow* m_window = nullptr; // borrowed handle

	VkInstance m_instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
	std::vector<std::string> m_supportedInstanceExtensions;

	VkSurfaceKHR m_surface = VK_NULL_HANDLE;

	void createInstance();
	void createSurface();

	static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
		VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
		const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);
};