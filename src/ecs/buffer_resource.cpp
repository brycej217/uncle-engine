#include "buffer_resource.h"

BufferResource::BufferResource(const std::string& id, const BufferDesc& desc, const void* data, const Device* device)
	: BufferResource(id, device)
{
	m_buffer = m_device->createBuffer(desc, data);
	m_count = m_buffer.count();
}

const VkWriteDescriptorSet BufferResource::GetDescriptorWrite(VkDescriptorSet& dstSet, uint32_t dstBinding)
{
	m_bufferInfo.buffer = vk();
	m_bufferInfo.offset = 0;
	m_bufferInfo.range = size();

	VkWriteDescriptorSet descriptorWrite
	{
		.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		.dstSet = dstSet,
		.dstBinding = dstBinding,
		.dstArrayElement = 0,
		.descriptorCount = 1,
		.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
		.pBufferInfo = &m_bufferInfo
	};
	return descriptorWrite;
}

void BufferResource::Resize(const VkDeviceSize addedSize, void* data)
{
	m_device->resizeBuffer(m_buffer, addedSize, data);
	m_count = m_buffer.count();
}

BufferResource::~BufferResource()
{
}
