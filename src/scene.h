#pragma once

#include <string>
#include <vector>

#include "structs.h"
#include "resource_manager.h"
#include "mesh.h"

class Scene
{
public:
	void Init(const Device* device, ResourceManager* resources);
	void LoadScene(const std::string& scenePath);
	const std::vector<ResourceHandle<Mesh>>& GetMeshes() const { return m_meshes; }

private:
	const Device* m_device;
	ResourceManager* m_resources;

	std::vector<ResourceHandle<Mesh>> m_meshes;
};