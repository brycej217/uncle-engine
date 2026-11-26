#include "terrain.h"
#include "utils.h"

namespace terrain
{
	ImportedModel BuildModel()
	{
		ImportedModel out{};

		// generate empty vertices in a grid
		ImportedMesh mesh{};
		mesh.vertices.resize(kVerticesPerSide * kVerticesPerSide);
		mesh.indices.reserve(kResolution * kResolution * 6);

		for (uint32_t x = 0; x < kResolution; ++x)
		{
			for (uint32_t z = 0; z < kResolution; ++z)
			{
				uint32_t i0 = x * kVerticesPerSide + z;
				uint32_t i1 = i0 + kVerticesPerSide; // 1 row below
				uint32_t i2 = i0 + 1;				// 1 column right
				uint32_t i3 = i1 + 1;				// 1 row 1 column
				mesh.indices.insert(mesh.indices.end(), { i0, i2, i1, i1, i2, i3 });
			}
		}
		out.meshes.push_back(std::move(mesh));

		// load textures
		out.textures.push_back(LoadTexture("C:/Users/bryce/OneDrive/Desktop/Assets/terrain_diff.jpg", TextureType::DIFFUSE)); // texture index 0 in model
		out.textures.push_back(LoadTexture("C:/Users/bryce/OneDrive/Desktop/Assets/terrain_rough.jpg", TextureType::ROUGHNESS)); // texture index 1

		// link up texture indices in imported model to material
		ImportedMaterial material
		{
			.diffuseTexture = 0,
			.normalTexture = -1,
			.roughnessTexture = 1
		};
		out.materials.push_back(material);
		
		ImportedPart part
		{
			.mesh = 0,
			.material = 0,
			.local = glm::translate(glm::mat4x4(1.0f), glm::vec3(-kSize * 0.5f, 0.0f, -kSize * 0.5f))
		};
		out.parts.push_back(part);

		return out;
	}
}