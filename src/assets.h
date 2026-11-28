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
	Handle<Model> Register(const std::string& key, const ImportedModel& model, bool generateLods = true);
	const Model* Get(Handle<Model> handle) const;
	
	Handle<GPUTexture> LoadEnvironment(const std::string& path);
	Handle<GPUTexture> LoadTexture(const std::string& path, TextureType type);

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
	Buffer& GetIndexBuffer() { return m_indexBuffer; }
	Buffer& GetTerrainBuffer() { return m_terrainBuffer; }

	// culling setter
	void SetMeshBounds(Handle<GPUMesh> mesh, const glm::vec3& center, float radius);
	void SetMaterialFlag(Handle<GPUMaterial> material, uint32_t flag);
	uint32_t EnvironmentMapMipLevels() { return m_envMipLevels; }
	void SetTerrainMaterial(const TerrainMaterial& m);
	TerrainLayer LoadTerrainLayer(const std::string& folder, float tiling);

private:
	const Device* m_device;
	Pool m_pool;
	GLTFImporter m_importer;
	std::vector<Model> m_models;
	std::vector<uint32_t> m_allIndices; // global index buffer (note ranges to pass into indexed calls)
	std::unordered_map<std::string, Handle<Model>> m_modelMap;

	// environment mapping
	uint32_t m_envMipLevels;
	Handle<GPUTexture> m_environment;

	Buffer m_meshBuffer;
	Buffer m_materialBuffer;
	Buffer m_instanceBuffer;
	Buffer m_indexBuffer;
	Buffer m_terrainBuffer;

	// private creators
	Handle<GPUMesh> CreateMesh(const ImportedMesh& mesh, bool generateLods);
	Handle<GPUTexture> CreateTexture(const ImportedTexture& texture);
	Handle<GPUMaterial> CreateMaterial(const ImportedMaterial& material, const std::vector<Handle<GPUTexture>>& textures);
};