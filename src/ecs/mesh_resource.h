#pragma once

#include "resource.h"
#include "buffer_resource.h"
#include "image_resource.h"
#include "resource_manager.h"
#include "structs.h"
#include "device.h"

class MeshResource : public Resource
{
public:
	explicit MeshResource(const std::string& id, const Device* device, ResourceManager* manager)
		: Resource(id)
		, m_device{ device }
		, m_manager{ manager }
		, m_drawItem{}
	{
	};
	~MeshResource() override;

	// upload constructor
	MeshResource(const std::string& id, const MeshData& desc, const Device* device, ResourceManager* manager);

	// accessor methods
	DrawItem GetDrawItem() const { return m_drawItem; }

private:
	const Device* m_device; // borrowed handle
	const ResourceManager* m_manager;
	DrawItem m_drawItem;
};