#pragma once

#include <string>
#include <vector>
#include <array>

#include "structs.h"
#include "resource_manager.h"
#include "buffer_resource.h"
#include "image_resource.h"

#include <tiny_gltf.h>

class Scene
{
public:
	void Init(const Device* device, ResourceManager* resources);
	void LoadGLTF(const std::string& scenePath);
	
	const std::vector<DrawItem> GetDrawItems() const;
	const DrawGlobals GetDrawGlobals() const;

private:
	const Device* m_device;
	ResourceManager* m_resources;

	std::vector<MeshRecord> m_records;

	// handles to global vertex and index buffers
	ResourceHandle<BufferResource> m_vertexBuffer; 
	ResourceHandle<BufferResource> m_indexBuffer;

	uint32_t m_numTextures = 0;
	std::vector<ResourceHandle<ImageResource>> m_textures;

	// declare list of primitive attributes to query and potentially add to a map of attributes
	static constexpr std::array<const char*, 5> kAttributes{ "POSITION", "NORMAL", "TANGENT", "TEXCOORD_0", "COLOR_0" };

	// GLTF parsing helper functions
	void GetMeshData(const tinygltf::Model& model, const tinygltf::Mesh& mesh, MeshRecord& record,
		std::vector<Vertex>& globalVertices, std::vector<uint32_t>& globalIndices);
	void GetMaterialData(const tinygltf::Model& model, const tinygltf::Mesh& mesh, MeshRecord& record);
	void CreateSceneResources(const std::vector<Vertex>& globalVertices, const std::vector<uint32_t>& globalIndices);

	// templated function for fetching index from index data based on component type
	template <typename T>
	uint32_t getIndex(const unsigned char* indexData, size_t i)
	{
		size_t indexStride = sizeof(T);
		return *reinterpret_cast<const T*>(indexData + i * indexStride);
	}
};