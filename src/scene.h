#pragma once

#include <string>
#include <vector>

#include "structs.h"
#include "resource_manager.h"
#include "mesh.h"
#include "texture.h"

#include <tiny_gltf.h>

class Scene
{
	struct MeshDef // mesh definitions for storing and uploads
	{
		const std::string name;
		std::vector<Vertex> vertices;
		std::vector<uint32_t> indices;

		const std::string texturePath;
		void* imageData;
		ImageDesc imageDesc;
	};

public:
	void Init(const Device* device, ResourceManager* resources);
	void ParseScene(const std::string& scenePath);
	const std::vector<ResourceHandle<Mesh>>& GetMeshes() const { return m_meshes; }
	const std::vector<ResourceHandle<Texture>>& GetTextures() const { return m_textures; }

private:
	const Device* m_device;
	ResourceManager* m_resources;

	std::vector<ResourceHandle<Mesh>> m_meshes;
	std::vector<ResourceHandle<Texture>> m_textures;

	const tinygltf::Image* GetBaseColorImage(const tinygltf::Model& model, const tinygltf::Primitive& primitive);
};