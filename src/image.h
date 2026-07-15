#pragma once

#include "vulkan/vulkan.h"
#include "vma/vk_mem_alloc.h"

/*
* Struct encapsulating all data required to create a texture object (VkImage + VkImageView)
*/
struct ImageDesc
{
	VkDeviceSize size;
	VkImageUsageFlags usage;
	VmaAllocationCreateFlags allocFlags;
};

class Image
{
public:
	Image() = default; // allow for null image to be created

	// delete copy operators
	Image(const Image&) = delete; // non-copy constructable
	Image& operator=(const Image&) = delete; // non-copy assignable

	// move operators

	// accessor methods
	const VkImage& vk() const { return m_handle; }
	const VkDeviceSize& size() const { return m_size; }
	void* map() const { return m_mapped; }

	void write(void* data, size_t size) { std::memcpy(m_mapped, data, size); }

	~Image() { reset(); }

private:
	VmaAllocator m_allocator = nullptr;
	VkImage m_handle = VK_NULL_HANDLE;
	VmaAllocation m_allocation = nullptr;
	VkDeviceSize m_size = 0;
	void* m_mapped = nullptr;

	VkImageView m_handleView = VK_NULL_HANDLE;

	void reset()
	{
		if (m_handle) vmaDestroyImage(m_allocator, m_handle, m_allocation);
	}
};