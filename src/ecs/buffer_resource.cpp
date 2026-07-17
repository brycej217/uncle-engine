#include "buffer_resource.h"

BufferResource::BufferResource(const std::string& id, const BufferDesc& desc, const void* data, const Device* device)
	: BufferResource(id, device)
{
	m_buffer = m_device->createBuffer(desc, data);
	m_count = 0; // TODO: find some way to input count
}

// TODO: path loading based on resource id
bool BufferResource::doLoad()
{
	return true;
}

bool BufferResource::doUnload()
{
	return false;
}
