#pragma once

#include <string>
#include <vector>
#include <array>

#include "structs.h"
#include "resource_manager.h"
#include "buffer_resource.h"
#include "image_resource.h"
#include "mesh_resource.h"
#include "utils.h"

#include <tiny_gltf.h>
#include <glm/glm.hpp>

class Loader
{
public:
	void Init(const Device* device, ResourceManager* resources);
	void Load(const std::string& scenePath);
	
	const std::vector<DrawItem> GetDrawItems() const;
	const DrawGlobals GetDrawGlobals() const;

private:
	const Device* m_device;
	ResourceManager* m_resources;

	std::vector<std::weak_ptr<MeshResource>> m_meshes;

	uint32_t m_numTextures = 0;
	std::vector<std::weak_ptr<ImageResource>> m_textures;

	// handles to global vertex and index buffers
	std::weak_ptr<BufferResource> m_vertexBuffer;
	std::weak_ptr<BufferResource> m_indexBuffer;
	std::weak_ptr<BufferResource> m_transformBuffer;
	std::weak_ptr<BufferResource> m_lightBuffer;

	// declare list of primitive attributes to query and potentially add to a map of attributes
	static constexpr std::array<const char*, 5> kAttributes{ "POSITION", "NORMAL", "TANGENT", "TEXCOORD_0", "COLOR_0" };

	// main loader functions
	std::vector<MeshData> LoadMeshes(const tinygltf::Model& model);
	std::vector<LightData> LoadLights(const tinygltf::Model& model);

	// mesh data loading functions
	MeshData LoadMesh(const tinygltf::Model& model, const tinygltf::Mesh& mesh, const int primitiveIndex);
	void GetMeshGeometry(const tinygltf::Model& model, const tinygltf::Primitive& primitive, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
	void GetMeshMaterial(const tinygltf::Model& model, const tinygltf::Primitive& primitive, std::vector<TextureData>& textures);

	// node transform extraction functions
	glm::mat4x4 GetNodeTransform(const tinygltf::Model& model, const int index, int tinygltf::Node::* field);
	bool NodeRecurse(const tinygltf::Model& model, const int index, int tinygltf::Node::* field, const tinygltf::Node& node,
		const glm::mat4x4& parentTransform, glm::mat4x4& transform);

	// GPU Resource Creation
	void CreateSceneResources(const std::vector<MeshData>& meshDatas, const std::vector<LightData>& lightDatas);

	// templated function for fetching index from index data based on component type
	template <typename T>
	uint32_t getIndex(const unsigned char* indexData, size_t i)
	{
		size_t indexStride = sizeof(T);
		return *reinterpret_cast<const T*>(indexData + i * indexStride);
	}

	float perlin(float x, float z);
	float fbm(float x, float z, int octaves = 5, float lacunarity = 2.0f, float gain = 0.5f);
};
