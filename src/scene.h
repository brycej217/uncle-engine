#pragma once

#include <string>
#include <vector>

#include "structs.h"

class Scene
{
public:
	void Init();
	void LoadScene(const std::string& scenePath);

	// accessor methods
	std::vector<Mesh>& GetMeshes() { return m_meshes; }

private:
	std::vector<Mesh> m_meshes;
};