#pragma once

#include "vulkan/vulkan.h"
#include "vma/vk_mem_alloc.h"

#include "structs.h"
#include "buffer.h"

class Instance;

/*
* Class abstracting interaction with GPU resource creation and state via Vulkan.
*/
class Device
{
public:
	void Init(const Instance& instance);

	// getter methods
	const VkDevice& vk() const { return m_device; }
	const SurfaceInfo& GetSurfaceInfo() const { return m_surfaceInfo; }
	const PhysicalDeviceInfo& GetPhysicalDeviceInfo() const { return m_physicalDeviceInfo; }
	VkQueue GetGraphicsQueue() const { return m_graphicsQueue; }
	
	// command buffer creation and recording methods
	VkCommandBuffer createCommandBuffer(bool begin = true);
	void endCommandBuffer(VkCommandBuffer commandBuffer);

	// resource creation factory functions
	Buffer createBuffer(const BufferDesc& desc);
	Buffer createBuffer(const BufferDesc& desc, void* data);

private:
	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;
	SurfaceInfo m_surfaceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

	VmaAllocator m_allocator;
	VkCommandPool m_transferPool;

	void selectPhysicalDevice(const Instance& instance);
	void createLogicalDevice();
	void createAllocator(const Instance& instance);
	void createTransferCommandPool();
};