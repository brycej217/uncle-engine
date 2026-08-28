#include "buffer_resource.h"

BufferResource::BufferResource(const std::string& id, const BufferDesc& desc, const void* data, const Device* device)
	: BufferResource(id, device)
{
	m_buffer = m_device->createBuffer(desc, data);
	m_count = m_buffer.count();
}

void BufferResource::Resize(const VkDeviceSize addedSize, void* data)
{
	m_device->resizeBuffer(m_buffer, addedSize, data);
	m_count = m_buffer.count();
}

BufferResource::~BufferResource()
{
}
