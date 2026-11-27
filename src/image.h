#pragma once

#include <utility>
#include <cstring>
#include <cmath>

#include "vulkan/vulkan.h"
#include "vma/vk_mem_alloc.h"

class Device;

/*
* Struct encapsulating all data required to create a texture object (VkImage + VkImageView)
*/
struct ImageDesc
{
	VkDeviceSize size;
	VkImageUsageFlags usage;
	VmaAllocationCreateFlags allocFlags;

	VkFormat format;
	VkImageLayout layout;
	VkImageAspectFlags aspect;
	uint32_t width;
	uint32_t height;
	uint32_t mipLevels = 1;
};

inline uint32_t MipLevelsFor(uint32_t width, uint32_t height)
{
	return static_cast<uint32_t>(std::floor(std::log2(std::max(width, height)))) + 1;
}

class Image
{
public:
	Image() = default; // allow for null image to be created

	// delete copy operators
	Image(const Image&) = delete; // non-copy constructable
	Image& operator=(const Image&) = delete; // non-copy assignable

	// move operators
	Image(Image&& other) noexcept // move constructor
		: m_device{ std::exchange(other.m_device, nullptr) }
		, m_allocator{ std::exchange(other.m_allocator, nullptr) }
		, m_handle{ std::exchange(other.m_handle, VK_NULL_HANDLE) }
		, m_viewHandle{ std::exchange(other.m_viewHandle, VK_NULL_HANDLE) }
		, m_allocation{ std::exchange(other.m_allocation, nullptr) }
		, m_desc{ std::exchange(other.m_desc, ImageDesc{}) }
		, m_mapped{ std::exchange(other.m_mapped, nullptr) }
	{}

	Image& operator=(Image&& other) noexcept
	{
		if (this != &other)
		{
			reset();
			m_device = std::exchange(other.m_device, nullptr);
			m_allocator = std::exchange(other.m_allocator, nullptr);
			m_handle = std::exchange(other.m_handle, VK_NULL_HANDLE);
			m_viewHandle = std::exchange(other.m_viewHandle, VK_NULL_HANDLE);
			m_allocation = std::exchange(other.m_allocation, nullptr);
			m_desc = std::exchange(other.m_desc, ImageDesc{});
			m_mapped = std::exchange(other.m_mapped, nullptr);
		}
		return *this;
	}


	// accessor methods
	const VkImage& vk() const { return m_handle; }
	const VkImageView& view() const { return m_viewHandle; }
	const VkDeviceSize& size() const { return m_desc.size; }
	const VkImageLayout layout() const { return m_desc.layout; }
	void* map() const { return m_mapped; }

	void write(void* data, size_t size) { std::memcpy(m_mapped, data, size); }

	~Image() { reset(); }

private:
	const Device* m_device = nullptr;
	VmaAllocator m_allocator = nullptr;
	VkImage m_handle = VK_NULL_HANDLE;
	VkImageView m_viewHandle = VK_NULL_HANDLE;
	VmaAllocation m_allocation = nullptr;
	ImageDesc m_desc;
	void* m_mapped = nullptr;

	// private constructor for use in factory creator
	Image(const Device* device, VmaAllocator allocator, VkImage handle, VkImageView viewHandle, VmaAllocation allocation, const ImageDesc& desc, void* mapped)
		: m_device{ device }
		, m_allocator{ allocator }
		, m_handle{ handle }
		, m_viewHandle{ viewHandle }
		, m_allocation{ allocation }
		, m_desc{ desc }
		, m_mapped{ mapped }
	{}

	void reset();

	friend class Device;
};