#pragma once

#include "structs.h"

#include <glm/glm.hpp>
#include <vector>
#include <tiny_gltf.h>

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