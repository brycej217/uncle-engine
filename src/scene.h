#pragma once

#include "resources.h"
#include "assets.h"
#include <vector>

class Scene
{
private:
	const Assets* m_assets;
	std::vector<GPUInstance> m_instances;

public:
	void Init(const Assets* assets);

	void Spawn(Handle<Model> handle, const glm::mat4x4& transform);
	
	std::vector<GPUInstance>& GetInstances() { return m_instances; }
};