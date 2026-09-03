#include "mesh_resource.h"

MeshResource::MeshResource(const std::string& id, const MeshData& desc, const Device* device, ResourceManager* manager)
	: Resource(id)
	, m_device{ device }
	, m_manager{ manager }
	, m_drawItem{}
{
	// request resource manager to append mesh data geometry to vertex and index ssbos
	DrawItem drawItem{};
	manager->AddGeometry(desc.vertices, desc.indices, drawItem);
	drawItem.transformIndex = manager->AddTransform(desc.transform);
	drawItem.diffuseTextureIndex = -1;
	drawItem.normalTextureIndex = -1;
	drawItem.roughnessTextureIndex = -1;

	for (auto& textureData : desc.textures)
	{
		switch(textureData.type)
		{
			case TextureType::DIFFUSE:
				drawItem.diffuseTextureIndex = manager->AddTexture(TextureType::DIFFUSE, textureData.image, textureData.texWidth, textureData.texHeight);
				break;
			case TextureType::NORMAL:
				drawItem.normalTextureIndex = manager->AddTexture(TextureType::NORMAL, textureData.image, textureData.texWidth, textureData.texHeight);
				break;
			case TextureType::ROUGHNESS:
				drawItem.roughnessTextureIndex = manager->AddTexture(TextureType::ROUGHNESS, textureData.image, textureData.texWidth, textureData.texHeight);
				break;
		}
	}

	
	m_drawItem = drawItem;
}

MeshResource::~MeshResource()
{

}