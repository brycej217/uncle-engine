#pragma once

#include "structs.h"

#include <glm/glm.hpp>
#include <vector>
#include <tiny_gltf.h>

struct ImportedTexture
{
	TextureType type;
	std::vector<uint8_t> pixels;
	uint32_t texSize;
	uint32_t texWidth;
	uint32_t texHeight;
};

struct ImportedMaterial
{
	int diffuseTexture = -1;
	int normalTexture = -1;
	int roughnessTexture = -1;
};

struct ImportedMesh
{
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
};

struct ImportedPart
{
	uint32_t mesh;
	uint32_t material;
	glm::mat4x4 local;
};

struct ImportedModel
{
	std::vector<ImportedTexture> textures;
	std::vector<ImportedMaterial> materials;
	std::vector<ImportedMesh> meshes;
	std::vector<ImportedPart> parts;
};

class GLTFImporter
{
public:
	ImportedModel Import(const std::string& path);

private:
	// declare list of primitive attributes to query and potentially add to a map of attributes
	static constexpr std::array<const char*, 5> kAttributes{ "POSITION", "NORMAL", "TANGENT", "TEXCOORD_0", "COLOR_0" };

	tinygltf::Model Parse(const std::string& path);
	void Walk(tinygltf::Model& model, int nodeIndex, const glm::mat4x4& parent, ImportedModel& out);
	ImportedMesh ExtractMesh(const tinygltf::Model& model, const tinygltf::Primitive& primitive);
	ImportedMaterial ExtractMaterial(const tinygltf::Model& model, const tinygltf::Primitive& primitive, ImportedModel& out);
	ImportedTexture ExtractTexture(const tinygltf::Model& model, const tinygltf::Texture& texture, TextureType type);


	// templated function for fetching index from index data based on component type
	template <typename T>
	uint32_t getIndex(const unsigned char* indexData, size_t i)
	{
		size_t indexStride = sizeof(T);
		return *reinterpret_cast<const T*>(indexData + i * indexStride);
	}
};