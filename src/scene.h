#pragma once

#include "resources.h"
#include "assets.h"
#include "terrain.h"
#include <vector>

class Scene
{
private:
	Assets* m_assets;
	
public:
	void Init(Assets* assets);

	void Spawn(Handle<Model> handle, const glm::mat4x4& transform, std::vector<GPUInstance>& out);
	void AddScatter(Handle<Model> model, const ScatterAsset& rule, std::vector<ScatterAsset>& out);
};