#include "resource_manager.h"

void ResourceManager::Init(const Device* device)
{
	m_device = device;

	// create reserved resources
	BufferDesc vertexBufferDesc
	{
		.size = sizeof(Vertex) * 1, // TODO: select good starting size
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(Vertex)
	};
	m_vertexBuffer = this->CreateResource<BufferResource>("RESERVED_vertex_buffer", vertexBufferDesc, nullptr, m_device);

	BufferDesc indexBufferDesc
	{
		.size = sizeof(uint32_t) * 1,
		.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(uint32_t)
	};
	m_indexBuffer = this->CreateResource<BufferResource>("RESERVED_index_buffer", indexBufferDesc, nullptr, m_device);

	BufferDesc transformBufferDesc
	{
		.size = sizeof(glm::mat4x4) * 1,
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(glm::mat4x4)
	};
	m_transformBuffer = this->CreateResource<BufferResource>("RESERVED_transform_buffer", transformBufferDesc, nullptr, m_device);

	// create default texture (white pixel)
	uint32_t pixel = 0xFFFFFFFF;
	ImageDesc pixelDesc
	{
		.size = sizeof(pixel),
		.usage = VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = VK_FORMAT_R8G8B8A8_SRGB,
		.layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = 1,
		.height = 1,
	};
	m_textures.push_back(this->CreateResource<ImageResource>("default_texture", pixelDesc, static_cast<void*>(&pixel), m_device));
}

/*
* Adds geometry to reserved vertex and index buffers
*/
void ResourceManager::AddGeometry(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, DrawItem& drawItem)
{
	// resize vertex and index buffers
	uint32_t oldVertexCount = m_vertexBuffer.lock()->GetCount();
	uint32_t oldIndexCount = m_indexBuffer.lock()->GetCount();

	m_vertexBuffer.lock()->Resize(sizeof(Vertex) * vertices.size(), (void*)vertices.data());
	m_indexBuffer.lock()->Resize(sizeof(uint32_t) * indices.size(), (void*)indices.data());

	// obtain starting index and count
	uint32_t newVertexCount = m_vertexBuffer.lock()->GetCount();
	uint32_t newIndexCount = m_indexBuffer.lock()->GetCount();

	// populate fields of draw item
	drawItem.indexCount = indices.size();
	drawItem.instanceCount = 1;
	drawItem.firstIndex = oldIndexCount;
	drawItem.vertexOffset = oldVertexCount;
	drawItem.firstInstance = 0;
}

uint32_t ResourceManager::AddTransform(const glm::mat4x4 transform)
{
	uint32_t oldTransformCount = m_transformBuffer.lock()->GetCount();
	m_transformBuffer.lock()->Resize(sizeof(glm::mat4x4), (void*)&transform);
	return oldTransformCount;
}

uint32_t ResourceManager::AddTexture(TextureType type, void* data, uint32_t width, uint32_t height)
{
	ImageDesc imageDesc
	{
		.size = static_cast<VkDeviceSize>(width * height * 4),
		.usage = VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = type == TextureType::DIFFUSE ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, // should not apply srgb decoding to normal/roughness maps
		.layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = static_cast<uint32_t>(width),
		.height = static_cast<uint32_t>(height),
	};

	m_textures.push_back(this->CreateResource<ImageResource>("texture" + std::to_string(m_textures.size()), imageDesc, data, m_device));
	return m_textures.size() - 1;
}

std::vector<std::weak_ptr<ImageResource>> ResourceManager::GetTextures() const
{
	std::vector<std::weak_ptr<ImageResource>> imageResources;
	for (const auto& image : m_textures)
	{
		imageResources.push_back(image);
	}
	return imageResources;
}
