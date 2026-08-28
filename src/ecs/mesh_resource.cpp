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
	drawItem.textureIndex = manager->AddTexture(desc.texture, desc.texWidth, desc.texHeight);
	m_drawItem = drawItem;
}

MeshResource::~MeshResource()
{

}