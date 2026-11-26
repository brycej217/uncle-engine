#pragma once

#include "pool.h"
#include "gltf_importer.h"
#include "device.h"

struct ModelPart
{
	uint32_t mesh;
	uint32_t material;
	glm::mat4x4 localTransform;
};

struct Model
{
	std::vector<ModelPart> parts;
};

// renderer facing layer which facilitates asset loading and requests pool allocations
class Assets
{
public:
	void Init(const Device* device);

	Handle<Model> Load(const std::string& path);
	const Model* Get(Handle<Model> handle) const;
	
	// typed access into pool tables
	template <typename T>
	const T* Get(Handle<T> handle) const
	{
		return m_pool.Get<T>(handle);
	}

	// table item access
	template <typename T>
	const std::vector<T>& GetItems() const { return m_pool.GetTable<T>().Items(); }

	// buffer creation
	void CreateGPUBuffers();
	void CreateGPUInstanceBuffer(std::vector<GPUInstance>& instances);

	// buffer getter and setters
	Buffer& GetMeshBuffer() { return m_meshBuffer; }
	Buffer& GetMaterialBuffer() { return m_materialBuffer; }
	Buffer& GetInstanceBuffer() { return m_instanceBuffer; }

private:
	const Device* m_device;
	Pool m_pool;
	GLTFImporter m_importer;
	std::vector<Model> m_models;
	std::unordered_map<std::string, Handle<Model>> m_modelMap;

	Buffer m_meshBuffer;
	Buffer m_materialBuffer;
	Buffer m_instanceBuffer;

	// private creators
	Handle<GPUMesh> CreateMesh(ImportedMesh& mesh);
	Handle<GPUTexture> CreateTexture(ImportedTexture& texture);
	Handle<GPUMaterial> CreateMaterial(ImportedMaterial& material, std::vector<Handle<GPUTexture>>& textures);
};