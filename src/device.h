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

	const VkDevice& vk() const { return m_device; }
	const SurfaceInfo& GetSurfaceInfo() const { return m_surfaceInfo; }

private:
	VkPhysicalDevice m_gpu;
	PhysicalDeviceInfo m_physicalDeviceInfo;
	SurfaceInfo m_surfaceInfo;

	VkDevice m_device;
	VkQueue m_graphicsQueue;
	VkQueue m_computeQueue;
	VkQueue m_transferQueue;

	VmaAllocator m_allocator;

	void selectPhysicalDevice(const Instance& instance);
	void createLogicalDevice();
	void createAllocator(const Instance& instance);

	// resource creation factory functions
	Buffer createBuffer(const BufferDesc& desc);
};