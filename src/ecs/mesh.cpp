#include "mesh.h"

Mesh::Mesh(const std::string& id, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const Device* device) 
	: Mesh(id)
{
	BufferDesc vertexBufferDesc
	{
		.size = sizeof(Vertex) * vertices.size(),
		.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
		.allocFlags = 0
	};
	vertexBuffer = device->createBuffer(vertexBufferDesc, vertices.data());

	BufferDesc indexBufferDesc
	{
		.size = sizeof(uint32_t) * indices.size(),
		.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
		.allocFlags = 0
	};
	indexBuffer = device->createBuffer(indexBufferDesc, indices.data());

	vertexCount = vertices.size();
	indexCount = indices.size();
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
