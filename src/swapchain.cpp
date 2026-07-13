#include "swapchain.h"

#include <GLFW/glfw3.h>

#include "utils.h"

void Swapchain::Init(GLFWwindow* const window, const Instance& instance, const Device& device)
{
	createSwapchain(window, instance, device);
}

/*
* Creates swapchain object
*/
void Swapchain::createSwapchain(GLFWwindow* const window, const Instance& instance, const Device& device, VkSwapchainKHR oldSwapchain)
{
	// query surface capabilities to find optimal format and present mode
	SurfaceInfo surfaceInfo = device.GetSurfaceInfo();
	VkSurfaceFormatKHR surfaceFormat = surfaceInfo.chooseFormat(VK_FORMAT_R8G8B8A8_SRGB, 
		VK_COLORSPACE_SRGB_NONLINEAR_KHR);
	VkPresentModeKHR presentMode = surfaceInfo.choosePresentMode(VK_PRESENT_MODE_MAILBOX_KHR);

	// configure extent by querying surface capabilities
	VkExtent2D extent{};

	// if current extent is UINT32_MAX then window extent is determined by swapchain (set by user (within extent bounds))
	const auto& capabilities = surfaceInfo.capabilities;
	if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max())
	{
		extent = capabilities.currentExtent;
	}
	else
	{
		// retrieve current window extent from glfw
		int width, height;
		glfwGetFramebufferSize(window, &width, &height);

		// set swapchain extent to fit with surface capability bounds
		extent = 
		{
			std::clamp<uint32_t>(width,  capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
			std::clamp<uint32_t>(height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height)
		};
	}

	// specify number of images applications wants present in the swapchain
	uint32_t desiredImageCount = 3;
	uint32_t imageCount = std::max(desiredImageCount, capabilities.minImageCount);
	if (capabilities.maxImageCount > 0) // if max image count == 0 then there is no upper limit imposed on image count by driver
	{
		imageCount = std::min(imageCount, capabilities.maxImageCount); // if a maximum is imposed then clamp image count to maximum
	}

	// create swapchain
	VkSwapchainCreateInfoKHR swapchainCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
		.surface = instance.GetSurface(),
		.minImageCount = imageCount,
		.imageFormat = surfaceFormat.format,
		.imageColorSpace = surfaceFormat.colorSpace,
		.imageExtent = extent,
		.imageArrayLayers = 1, // only one array layer per image
		.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, // will be used as color render output
		.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, // graphics and present queues are identical
		.preTransform = capabilities.currentTransform,
		.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, // window output should not be composited with overlapping windows
		.presentMode = presentMode, // ideally MAILBOX but fallback to FIFO
		.clipped = VK_TRUE, // pixels occluded by other windows will not be rendered
		.oldSwapchain = oldSwapchain // used when recreating swapchain (new swapchain can use old data)
	};
	
	VK_CHECK(vkCreateSwapchainKHR(device.vk(), &swapchainCreateInfo, nullptr, &m_swapchain), 
		"Failed to create swapchain");

	// destroy old swapchain if it exists
	if (oldSwapchain != VK_NULL_HANDLE)
	{
		vkDestroySwapchainKHR(device.vk(), oldSwapchain, nullptr); 
	}

	// retrieve swapchain images
	uint32_t swapchainImageCount = 0;
	vkGetSwapchainImagesKHR(device.vk(), m_swapchain, &swapchainImageCount, nullptr);
	m_swapchainImages.resize(swapchainImageCount);
	vkGetSwapchainImagesKHR(device.vk(), m_swapchain, &swapchainImageCount, m_swapchainImages.data());

	// create swapchain image views
	VkImageViewCreateInfo imageViewCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = surfaceFormat.format,
		.subresourceRange =
		{
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.baseMipLevel = 0,
			.levelCount = 1,
			.baseArrayLayer = 0,
			.layerCount = 1
		}
	};

	m_swapchainImageViews.resize(m_swapchainImages.size());
	for (uint32_t i = 0; i < static_cast<uint32_t>(m_swapchainImages.size()); ++i)
	{
		imageViewCreateInfo.image = m_swapchainImages[i];
		VK_CHECK(vkCreateImageView(device.vk(), &imageViewCreateInfo, nullptr, &m_swapchainImageViews[i]),
			"Failed to create image view");
	}

	// store swapchain information for later use
	m_swapchainInfo =
	{
		.extent = extent,
		.surfaceFormat = surfaceFormat,
		.presentMode = presentMode,
		.imageCount = swapchainImageCount
	};
}

void Swapchain::Resize(GLFWwindow* const window, Instance& instance, Device& device)
{
	vkDeviceWaitIdle(device.vk()); // wait until device is idle before recreating swapchain
	for (auto& view : m_swapchainImageViews)
	{
		vkDestroyImageView(device.vk(), view, nullptr);
	}
	createSwapchain(window, instance, device, m_swapchain);
}
