#pragma once

#include <vector>

#include "resource.h"
#include "buffer.h"
#include "structs.h"
#include "device.h"

class Mesh : public Resource
{
public:
	explicit Mesh(const std::string& id) : Resource(id) {};
	~Mesh() override { Unload(); }

	// upload constructor
	Mesh(const std::string& id, std::vector<Vertex>& vertices, 
		std::vector<uint32_t>& indices, const Device* device);

	// accessor methods
	const VkBuffer& GetVertexBuffer() const { return vertexBuffer.vk(); }
	const VkBuffer& GetIndexBuffer() const { return indexBuffer.vk(); }
	const uint32_t GetVertexCount() const { return vertexCount; }
	const uint32_t GetIndexCount() const { return indexCount; }

protected:
	bool doLoad() override;
	bool doUnload() override;

private:
	Buffer vertexBuffer;
	Buffer indexBuffer;
	uint32_t vertexCount = 0;
	uint32_t indexCount = 0;
};