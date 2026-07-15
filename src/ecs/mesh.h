#pragma once

#include <vector>

#include "resource.h"
#include "buffer.h"
#include "structs.h"
#include "device.h"

class Mesh : public Resource
{
public:
	explicit Mesh(const std::string& id, const Device* device) 
		: Resource(id)
		, m_device{device}
	{};
	~Mesh() override { Unload(); }

	// upload constructor
	Mesh(const std::string& id, std::vector<Vertex>& vertices, 
		std::vector<uint32_t>& indices, const Device* device);

	// accessor methods
	const VkBuffer& GetVertexBuffer() const { return m_vertexBuffer.vk(); }
	const VkBuffer& GetIndexBuffer() const { return m_indexBuffer.vk(); }
	const uint32_t GetVertexCount() const { return m_vertexCount; }
	const uint32_t GetIndexCount() const { return m_indexCount; }

protected:
	bool doLoad() override;
	bool doUnload() override;

private:
	const Device* m_device; // borrowed handle

	Buffer m_vertexBuffer;
	Buffer m_indexBuffer;
	uint32_t m_vertexCount = 0;
	uint32_t m_indexCount = 0;
};