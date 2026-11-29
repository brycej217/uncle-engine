#include "assets.h"
#include "utils.h"
#include <meshoptimizer.h>
#include <stb_image.h>
#include <filesystem>

namespace
{
	struct MeshLods
	{
		std::vector<std::vector<uint32_t>> indices; // one index list per level, all into the same vertices
		std::vector<float> errors; // mesh units
	};

	MeshLods BuildLods(const ImportedMesh& mesh, bool simplify)
	{
		MeshLods out;
		if (!simplify || mesh.vertices.empty())
		{
			out.indices.push_back(mesh.indices); // terrain etc: as-is
			out.errors.push_back(0.0f);
			return out;
		}

		const float* positions = &mesh.vertices[0].position.x; // position is Vertex's first member
		const size_t vertexCount = mesh.vertices.size();
		const size_t stride = sizeof(Vertex);

		// converts meshopt's relative error (fraction of mesh size) into mesh units
		const float errorScale = meshopt_simplifyScale(positions, vertexCount, stride);

		// lod 0: original triangles, reordered for the GPU's vertex cache
		std::vector<uint32_t> lod0(mesh.indices.size());
		meshopt_optimizeVertexCache(lod0.data(), mesh.indices.data(), mesh.indices.size(), vertexCount);
		out.indices.push_back(std::move(lod0));
		out.errors.push_back(0.0f);

		// each further level keeps 1/4 of the previous triangle count, always simplified from the original
		size_t target = mesh.indices.size();
		for (uint32_t l = 1; l < kMaxLods; ++l)
		{
			target = (target / 4) / 3 * 3; // whole triangles
			if (target < 3 * 64) break; // too small to be worth a level

			std::vector<uint32_t> lod(mesh.indices.size());
			float relError = 0.0f;
			size_t count = meshopt_simplify(lod.data(), mesh.indices.data(), mesh.indices.size(),
				positions, vertexCount, stride,
				target,
				0.5f, // max error allowed; selection below decides when a level is acceptable
				0, &relError);

			if (count >= out.indices.back().size() * 9 / 10) break; // simplifier stalled: no real gain

			lod.resize(count);
			meshopt_optimizeVertexCache(lod.data(), lod.data(), count, vertexCount);
			out.indices.push_back(std::move(lod));
			out.errors.push_back(relError * errorScale);
		}
		return out;
	}
}

void Assets::Init(const Device* device)
{
	m_device = device;

	// create default texture (white pixel)
	GPUTexture gpuTexture;

	uint32_t pixel = 0xFFFFFFFF;
	ImageDesc pixelDesc
	{
		.size = sizeof(pixel),
		.usage = VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = VK_FORMAT_R8G8B8A8_SRGB,
		.layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = 1,
		.height = 1,
	};
	gpuTexture.image = m_device->createImage(pixelDesc, &pixel);

	// upload to pool
	m_pool.Add<GPUTexture>(std::move(gpuTexture));
}

Handle<Model> Assets::Load(const std::string& path)
{
	// return handle if in map
	if (m_modelMap.find(path) != m_modelMap.end())
	{
		return m_modelMap[path];
	}

	// otherwise register imported model
	ImportedModel model = m_importer.Import(path);
	return Register(path, model);
}

Handle<Model> Assets::Register(const std::string& key, const ImportedModel& importedModel, bool generateLods)
{
	// upload GPU resources
	std::vector<Handle<GPUMesh>> meshes;
	for (auto& importedMesh : importedModel.meshes)
	{
		meshes.push_back(CreateMesh(importedMesh, generateLods)); // push back handle into slot corresponding to this mesh
	}

	std::vector<Handle<GPUTexture>> textures;
	for (auto& importedTexture : importedModel.textures)
	{
		textures.push_back(CreateTexture(importedTexture));
	}

	std::vector<Handle<GPUMaterial>> materials;
	for (auto& importedMaterial : importedModel.materials)
	{
		materials.push_back(CreateMaterial(importedMaterial, textures));
	}

	// construct model
	Model model{};

	for (auto& p : importedModel.parts)
	{
		model.parts.push_back({ meshes[p.mesh].index, materials[p.material].index, p.local });
	}

	// add to model vector
	Handle<Model> handle{ static_cast<uint32_t>(m_models.size()) };
	m_models.push_back(std::move(model));

	// register model handle in map
	m_modelMap[key] = handle;

	return handle;
}

Handle<GPUTexture> Assets::LoadEnvironment(const std::string& path)
{
	ImportedTexture hdr = LoadHDR(path);
	m_envMipLevels = uint32_t(std::floor(std::log2(std::max(hdr.texWidth, hdr.texHeight)))) + 1;
	return m_environment = CreateTexture(hdr);
}

Handle<GPUTexture> Assets::LoadTexture(const std::string& path, TextureType type)
{
	int w, h, c;
	stbi_uc* data = stbi_load(path.c_str(), &w, &h, &c, STBI_rgb_alpha);  // always 4 channels
	if (!data) throw std::runtime_error("Failed to load texture: " + path);

	ImportedTexture tex{};
	tex.texWidth = w;
	tex.texHeight = h;
	tex.type = type; // DIFFUSE -> sRGB; anything else -> UNORM
	tex.pixels.assign(data, data + size_t(w) * h * 4);
	stbi_image_free(data);

	return CreateTexture(tex);
}

Handle<GPUMesh> Assets::CreateMesh(const ImportedMesh& mesh, bool generateLods)
{
	GPUMesh gpuMesh{};
	GPUMeshBacking gpuMeshBacking{};

	BufferDesc vertexBufferDesc
	{
		.size = sizeof(Vertex) * mesh.vertices.size(),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(Vertex)
	};

	// create mesh and fill in backing
	gpuMeshBacking.vertexBuffer = m_device->createBuffer(vertexBufferDesc, mesh.vertices.data());
	gpuMesh.vertexBuffer = bufferAddress(m_device->vk(), gpuMeshBacking.vertexBuffer.vk());

	// generate LODs
	MeshLods lods = BuildLods(mesh, generateLods);
	gpuMesh.lodCount = static_cast<uint32_t>(lods.indices.size());
	for (uint32_t l = 0; l < gpuMesh.lodCount; ++l)
	{
		gpuMesh.lodFirstIndex[l] = static_cast<uint32_t>(m_allIndices.size());
		gpuMesh.lodIndexCount[l] = static_cast<uint32_t>(lods.indices[l].size());
		gpuMesh.lodError[l] = lods.errors[l];
		m_allIndices.insert(m_allIndices.end(), lods.indices[l].begin(), lods.indices[l].end());
	}

	//// BOUNDS

	// compute bounds for mesh
	glm::vec3 lo(FLT_MAX);
	glm::vec3 hi(-FLT_MAX);
	for (const Vertex& v : mesh.vertices)
	{
		lo = glm::min(lo, v.position);
		hi = glm::max(hi, v.position);
	}
	glm::vec3 center = (lo + hi) * 0.5f;

	// radius is calculated by looping through all points and finding distance to center
	float r2 = 0.0f;
	for (const Vertex& v : mesh.vertices)
	{
		r2 = std::max(r2, glm::dot(v.position - center, v.position - center));
	}

	gpuMesh.boundsCenter = center;
	gpuMesh.boundsRadius = std::sqrt(r2);
	
	// upload to pool
	m_pool.Add<GPUMeshBacking>(std::move(gpuMeshBacking));
	return m_pool.Add<GPUMesh>(gpuMesh);
}

Handle<GPUTexture> Assets::CreateTexture(const ImportedTexture& texture)
{
	if (texture.pixels.empty())
	{
		return Handle<GPUTexture>{ 0 };
	}
		
	GPUTexture gpuTexture{};

	const bool hdr = texture.type == TextureType::HDR;
	ImageDesc imageDesc
	{
		.size = VkDeviceSize(texture.texWidth) * texture.texHeight * (hdr ? 8 : 4),
		.usage = VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = hdr ? VK_FORMAT_R16G16B16A16_SFLOAT
			  : (texture.type == TextureType::DIFFUSE ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM), // diffuse uses srgb otherwise unorm
		.layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = static_cast<uint32_t>(texture.texWidth),
		.height = static_cast<uint32_t>(texture.texHeight),
		.mipLevels = MipLevelsFor(texture.texWidth, texture.texHeight)
	};

	gpuTexture.image = m_device->createImage(imageDesc, texture.pixels.data());

	// upload to pool
	return m_pool.Add<GPUTexture>(std::move(gpuTexture));
}

Handle<GPUMaterial> Assets::CreateMaterial(const ImportedMaterial& material, const std::vector<Handle<GPUTexture>>& textures)
{
	auto index = [&](int localIndex)
	{
		return localIndex == -1 ? -1 : textures[localIndex].index;
	};

	GPUMaterial gpuMaterial
	{
		.diffuseTexture = index(material.diffuseTexture),
		.normalTexture = index(material.normalTexture),
		.roughnessTexture = index(material.roughnessTexture)
	};

	// upload to pool
	return m_pool.Add<GPUMaterial>(gpuMaterial);
}

const Model* Assets::Get(Handle<Model> handle) const
{
	return &m_models[handle.index];
}

void Assets::CreateGPUBuffers()
{
	std::vector<GPUMesh> meshes = GetItems<GPUMesh>();
	std::vector<GPUMaterial> materials = GetItems<GPUMaterial>();

	BufferDesc meshBufferDesc
	{
		.size = sizeof(GPUMesh) * static_cast<uint32_t>(meshes.size()),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(GPUMesh)
	};

	BufferDesc materialBufferDesc
	{
		.size = sizeof(GPUMaterial) * static_cast<uint32_t>(materials.size()),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(GPUMaterial)
	};

	BufferDesc indexBufferDesc
	{
		.size = sizeof(uint32_t) * static_cast<uint32_t>(m_allIndices.size()),
		.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(uint32_t)
	};

	// create buffers
	m_meshBuffer = m_device->createBuffer(meshBufferDesc, meshes.data());
	m_materialBuffer = m_device->createBuffer(materialBufferDesc, materials.data());
	m_indexBuffer = m_device->createBuffer(indexBufferDesc, m_allIndices.data());
	m_allIndices = {}; // release CPU copy
}

void Assets::CreateGPUInstanceBuffer(std::vector<GPUInstance>& instances)
{
	BufferDesc instanceBufferDesc
	{
		.size = sizeof(GPUInstance) * static_cast<uint32_t>(instances.size()),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(GPUInstance)
	};

	m_instanceBuffer = m_device->createBuffer(instanceBufferDesc, instances.data());
}

void Assets::SetMeshBounds(Handle<GPUMesh> mesh, const glm::vec3& center, float radius)
{
	GPUMesh* gpuMesh = m_pool.Get(Handle<GPUMesh>{ mesh.index });
	gpuMesh->boundsCenter = center;
	gpuMesh->boundsRadius = radius;
}

void Assets::SetMaterialFlag(Handle<GPUMaterial> material, uint32_t flag)
{
	GPUMaterial* m = m_pool.Get(Handle<GPUMaterial>{ material.index });
	m->flags = flag;
}

void Assets::SetTerrainMaterial(const TerrainMaterial& m)
{
	m_terrainBuffer = m_device->createBuffer({
	.size = sizeof(TerrainMaterial),
	.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
	.allocFlags = 0, .typeSize = sizeof(TerrainMaterial) }, &m);
}

TerrainLayer Assets::LoadTerrainLayer(const std::string& folder, float tiling)
{
	namespace fs = std::filesystem;
	const fs::path dir = folder;

	const std::string stem = dir.stem().string();
	const size_t cut = stem.rfind('_');
	const std::string name = stem.substr(0, cut);
	const std::string res = stem.substr(cut + 1);

	// first existing textures/<name>_<map>_<res>.<jpg|png>, or empty
	auto find = [&](const std::string& map) -> std::string
		{
			for (const char* ext : { ".jpg", ".png" })
			{
				fs::path p = dir / "textures" / (name + "_" + map + "_" + res + ext);
				if (fs::exists(p)) return p.string();
			}
			return {};
		};

	TerrainLayer layer{ .tiling = tiling };

	const std::string diff = find("diff");
	if (diff.empty()) throw std::runtime_error("No diffuse map in " + folder);
	layer.albedo = LoadTexture(diff, TextureType::DIFFUSE).index;

	std::string nor = find("nor_gl");
	if (nor.empty()) { nor = find("nor_dx"); layer.packing |= kLayerNormalDX; }
	if (nor.empty()) throw std::runtime_error("No normal map in " + folder);
	layer.normal = LoadTexture(nor, TextureType::NORMAL).index;

	std::string arm = find("arm");
	if (arm.empty()) { arm = find("rough"); layer.packing |= kLayerRoughOnly; }
	if (arm.empty()) throw std::runtime_error("No arm/rough map in " + folder);
	layer.arm = LoadTexture(arm, TextureType::ROUGHNESS).index;

	std::printf("terrain layer %s: %s, %s normals\n", name.c_str(),
		(layer.packing & kLayerRoughOnly) ? "rough" : "arm",
		(layer.packing & kLayerNormalDX) ? "dx" : "gl");
	return layer;
}