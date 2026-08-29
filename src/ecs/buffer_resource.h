#pragma once

#include <vector>

#include "resource.h"
#include "buffer.h"
#include "structs.h"
#include "device.h"

class BufferResource : public Resource
{
public:
	explicit BufferResource(const std::string& id, const Device* device) 
		: Resource(id)
		, m_device{device}
	{};
	~BufferResource() override;

	// upload constructor
	BufferResource(const std::string& id, const BufferDesc& desc, const void* data, const Device* device);

	// accessor methods
	const VkBuffer& vk() const { return m_buffer.vk(); }
	const VkDeviceSize size() const { return m_buffer.size(); }
	const uint32_t GetCount() const { return m_count; }
	const VkWriteDescriptorSet GetDescriptorWrite(VkDescriptorSet& dstSet, uint32_t dstBinding);

	// modifier methods
	void Resize(const VkDeviceSize addedSize, void* data);

private:
	const Device* m_device; // borrowed handle

	Buffer m_buffer;
	uint32_t m_count = 0;
	VkDescriptorBufferInfo m_bufferInfo;
};