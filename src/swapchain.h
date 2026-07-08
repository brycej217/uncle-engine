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
private:
	struct SwapchainInfo
	{
		VkExtent2D extent;
		VkSurfaceFormatKHR surfaceFormat;
		VkPresentModeKHR presentMode;
	};

public:
	void Init(GLFWwindow* const window, const Instance& instance, const Device& device);

private:
	VkSwapchainKHR m_swapchain;
	SwapchainInfo m_swapchainInfo;
	std::vector<VkImage> m_swapchainImages;
	std::vector<VkImageView> m_swapchainImageViews;

	void createSwapchain(GLFWwindow* const window, const Instance& instance, const Device& device);
};