#pragma once

#include <vulkan/vulkan.h>

#include "instance.h"
#include "device.h"

struct GLFWwindow;

/*
* Class abstracting swapchain: set of N images that Vuklan and OS compositor share ownership of.
* Handles handing images back and forth from Vulkan and OS.
* Handles rendering into images to handed to presentation engine.
*/
class Swapchain
{
public:
	void Init(GLFWwindow* window, const Instance* instance, const Device* device);
	void Resize();


	// getter methods
	const VkSwapchainKHR& const vk() { return m_swapchain; }
	const SwapchainInfo& const GetInfo() { return m_swapchainInfo; }
	const VkImage& const GetImage(uint32_t index) { return m_swapchainImages[index]; }
	const VkImageView& const GetImageView(uint32_t index) { return m_swapchainImageViews[index]; }

private:
	// borrowed handles
	GLFWwindow* m_window;
	const Instance* m_instance = nullptr;
	const Device* m_device = nullptr;

	VkSwapchainKHR m_swapchain;
	SwapchainInfo m_swapchainInfo;
	std::vector<VkImage> m_swapchainImages;
	std::vector<VkImageView> m_swapchainImageViews;

	void createSwapchain(VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE);
};