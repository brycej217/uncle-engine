#pragma once

#include <string>
#include <vector>

#include "structs.h"
#include "resource_manager.h"

class Scene
{
public:
	void Init(const ResourceManager* resources);
	void LoadScene(const std::string& scenePath);

	// accessor methods
	std::vector<Mesh>& GetMeshes() { return m_meshes; }

private:
	const ResourceManager* m_resources;

	std::vector<Mesh> m_meshes;
};