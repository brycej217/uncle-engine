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
	void Init(GLFWwindow* const window, const Instance& instance, Device& device);
	void Resize(GLFWwindow* const window, Instance& instance, Device& device);


	// getter methods
	const VkSwapchainKHR& const vk() { return m_swapchain; }
	const SwapchainInfo& const GetInfo() { return m_swapchainInfo; }
	const VkImage& const GetImage(uint32_t index) { return m_swapchainImages[index]; }
	const VkImageView& const GetImageView(uint32_t index) { return m_swapchainImageViews[index]; }

private:
	VkSwapchainKHR m_swapchain;
	SwapchainInfo m_swapchainInfo;
	std::vector<VkImage> m_swapchainImages;
	std::vector<VkImageView> m_swapchainImageViews;

	void createSwapchain(GLFWwindow* const window, const Instance& instance, Device& device, VkSwapchainKHR oldSwapchain = VK_NULL_HANDLE);
};