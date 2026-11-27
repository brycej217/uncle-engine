#pragma once

#include "vulkan/vulkan.h"
#include "vma/vk_mem_alloc.h"

#include "structs.h"
#include "buffer.h"
#include "image.h"

class Instance;

/*
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
public:
	void Init(const Instance* instance);

	// getter methods
	const VkDevice& vk() const { return m_device; }
	const PhysicalDeviceInfo& GetPhysicalDeviceInfo() const { return m_physicalDeviceInfo; }
	VkQueue GetGraphicsQueue() const { return m_graphicsQueue; }
	const SurfaceInfo GetSurfaceInfo() const;
	
	// command buffer creation and recording methods
	VkCommandBuffer createCommandBuffer(bool begin = true) const;
	void endCommandBuffer(VkCommandBuffer commandBuffer) const;

	// resource creation factory functions
	Buffer createBuffer(const BufferDesc& desc) const;
	Buffer createBuffer(const BufferDesc& desc, const void* data) const;
	void resizeBuffer(Buffer& buffer, const VkDeviceSize addedSize, const void* data) const;
	Image createImage(const ImageDesc& desc) const;
	Image createImage(const ImageDesc& desc, const void* data) const;
	void transitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
		VkImageAspectFlags aspectMask, uint32_t baseMipLevel = 0, uint32_t levelCount = VK_REMAINING_MIP_LEVELS) const;

private:
	const Instance* m_instance = nullptr; // borrowed instance handle

	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

	VmaAllocator m_allocator;
	VkCommandPool m_transferPool;
	VkCommandPool m_uploadPool;

	void selectPhysicalDevice();
	void createLogicalDevice();
	void createAllocator();
	void createTransferCommandPool();
	void createUploadCommandPool();

	Image allocateImage(const ImageDesc& desc) const;
	void  generateMipmaps(VkCommandBuffer cmd, VkImage image, const ImageDesc& desc) const;
};