#include "scene.h"

void Scene::Init(Assets* assets)
{
	m_assets = assets;
}

void Scene::Spawn(Handle<Model> handle, const glm::mat4x4& transform, std::vector<GPUInstance>& out)
{
	const Model* model = m_assets->Get(handle);

	// create and push an instance for each model part
	for (const auto& part : model->parts)
	{
		out.push_back({
			.transform = transform * part.localTransform,
			.mesh = part.mesh,
			.material = part.material
			}
		);
	}
}

void Scene::AddScatter(Handle<Model> model, const ScatterAsset& rule, std::vector<ScatterAsset>& out)
{
	for (const auto& part : m_assets->Get(model)->parts)
	{
		ScatterAsset asset = rule;
		asset.local = rule.local * part.localTransform;
		asset.mesh = part.mesh;
		asset.material = part.material;
		out.push_back(asset);
	}
}
