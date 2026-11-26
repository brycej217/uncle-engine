#include "scene.h"

void Scene::Init(const Assets* assets)
{
	m_assets = assets;
}

void Scene::Spawn(Handle<Model> handle, const glm::mat4x4& transform)
{
	const Model* model = m_assets->Get(handle);

	// create and push an instance for each model part
	for (const auto& part : model->parts)
	{
		m_instances.push_back({
			.transform = transform * part.localTransform,
			.mesh = part.mesh,
			.material = part.material
			}
		);
	}
}
