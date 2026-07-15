#include "mesh.h"

Mesh::Mesh(const std::string& id, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const Device* device) 
	: Mesh(id, device)
{
	BufferDesc vertexBufferDesc
	{
		.size = sizeof(Vertex) * vertices.size(),
		.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
		.allocFlags = 0
	};
	m_vertexBuffer = m_device->createBuffer(vertexBufferDesc, vertices.data());

	BufferDesc indexBufferDesc
	{
		.size = sizeof(uint32_t) * indices.size(),
		.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
		.allocFlags = 0
	};
	m_indexBuffer = m_device->createBuffer(indexBufferDesc, indices.data());

	m_vertexCount = vertices.size();
	m_indexCount = indices.size();
}

// TODO: path loading based on resource id
bool Mesh::doLoad()
{
	return true;
}

bool Mesh::doUnload()
{
	return false;
}
