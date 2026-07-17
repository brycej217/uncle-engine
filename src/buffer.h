#pragma once

#include <utility>

#include "vulkan/vulkan.h"
#include "vma/vk_mem_alloc.h"

/*
* Struct encapsulating all data required to create a buffer object
*/
struct BufferDesc
{
	VkDeviceSize size; // size is just a typedef for uint64_t
	VkBufferUsageFlags usage;
	VmaAllocationCreateFlags allocFlags; // specifies memory properties for allocation (mapped, sequential write, etc.)
};

class Buffer
{
public:
	Buffer() = default; // allow for null buffer to be created

	// delete copy operators
	Buffer(const Buffer&) = delete; // non-copy constructable
	Buffer& operator=(const Buffer&) = delete; //non-copy assignable

	/*
	* define move operators
	* noexcept to signal to container classes that move semantics are usable
	* need exchange because if old values still had original handles destructor would be called on same buffer object
	*/
	Buffer(Buffer&& other) noexcept 
		: m_allocator{ std::exchange(other.m_allocator, nullptr) }
		, m_handle{ std::exchange(other.m_handle, VK_NULL_HANDLE) }
		, m_allocation{ std::exchange(other.m_allocation, nullptr) }
		, m_size{ std::exchange(other.m_size, 0) }
		, m_mapped { std::exchange(other.m_mapped, nullptr) }
	{}

	Buffer& operator=(Buffer&& other) noexcept
	{
		if (this != &other)
		{
			reset();
			m_allocator = std::exchange(other.m_allocator, nullptr);
			m_handle = std::exchange(other.m_handle, VK_NULL_HANDLE);
			m_allocation = std::exchange(other.m_allocation, nullptr);
			m_size = std::exchange(other.m_size, 0);
			m_mapped = std::exchange(other.m_mapped, nullptr);
		}
		return *this;
	}

	// helper get functions
	const VkBuffer& vk() const { return m_handle; }
	const VkDeviceSize& size() const { return m_size; }
	void* map() const { return m_mapped; }

	void write(const void* data, size_t size) { std::memcpy(m_mapped, data, size); }

	~Buffer() { reset(); }

private:
	VmaAllocator m_allocator = nullptr; // borrowed (used for destructor)
	VkBuffer m_handle = VK_NULL_HANDLE;
	VmaAllocation m_allocation = nullptr; // used for memory access
	VkDeviceSize m_size = 0;
	void* m_mapped = nullptr;

	// private constructor used by device factory function
	Buffer(VmaAllocator allocator, VkBuffer handle, VmaAllocation allocation, VkDeviceSize size, void* mapped)
		: m_allocator{ allocator }
		, m_handle{ handle }
		, m_allocation{ allocation } 
		, m_size {size}
		, m_mapped {mapped}
	{}

	void reset() // move destruction to reset function to allow for destruction while object is alive
	{
		// since we have reference to vma allocator, buffers can destroy themselves
		if (m_handle) vmaDestroyBuffer(m_allocator, m_handle, m_allocation);
	}

	friend class Device;
};