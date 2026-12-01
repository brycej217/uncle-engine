#include "renderer.h"
#include "terrain.h"

#include <filesystem>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_access.hpp>

#include "utils.h"

namespace
{
	// global memory barrier: everything in src stage/access completes and is visible before dst
	void memoryBarrier(VkCommandBuffer cmd, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
		VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
	{
		VkMemoryBarrier2 barrier
		{ 
			.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
			.srcStageMask = srcStage, 
			.srcAccessMask = srcAccess,
			.dstStageMask = dstStage, 
			.dstAccessMask = dstAccess 
		};
		VkDependencyInfo dependencyInfo
		{ 
			.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
			.memoryBarrierCount = 1, 
			.pMemoryBarriers = &barrier 
		};
		vkCmdPipelineBarrier2(cmd, &dependencyInfo);
	}
}

void Renderer::Init(GLFWwindow* const window, const Instance* instance, const Device* device, Assets* assets)
{
	// set borrowed handles
	m_window = window;
	m_instance = instance;
	m_device = device;
	m_assets = assets;

	m_frames.resize(kFrames); // frames must exist before functions index them

	m_swapchain.Init(window, m_instance, m_device);
	createPipelineLayout();
	createGraphicsPipeline();
	createShadowPipeline();
	createSkyPipeline();
	createComputePipelines();
	createRenderingObjects();
	createTerrainBuildPipeline();
	createSynchronizationObjects();
}

/*
* Updates uniform camera buffer with updated camera view and projection matrix
*/
void Renderer::Update(Camera* camera, float deltaTime)
{
	VkExtent2D extent = m_swapchain.GetInfo().extent;
	float aspectRatio = static_cast<float>(extent.width) / static_cast<float>(extent.height);

	m_uniforms.view = camera->GetViewMatrix();
	m_uniforms.proj = camera->GetProjectionMatrix(aspectRatio, 0.1f, 15000.0f);
	m_uniforms.cameraPos = camera->GetPosition();
	m_uniforms.time = m_currentFrame; // TODO fix

	const glm::mat4 invView = glm::inverse(m_uniforms.view);
	const glm::vec3 camPos = glm::vec3(invView[3]);
	const glm::vec3 forward = -glm::normalize(glm::vec3(invView[2]));

	// field of view from the projection: works whatever depth/Y convention it uses
	const float tanV = 1.0f / std::abs(m_uniforms.proj[1][1]);
	const float tanH = 1.0f / std::abs(m_uniforms.proj[0][0]);
	const float k2 = tanH * tanH + tanV * tanV;
	const float n = 0.1f, f = kShadowDistance;

	// distance along forward where near and far corners are equally far (smallest sphere)
	const float z = std::min(0.5f * (f + n) * (1.0f + k2), f);
	m_shadowRadius = std::ceil(std::sqrt((f - z) * (f - z) + f * f * k2)); // constant across frames
	const glm::vec3 center = camPos + forward * z;

	const glm::vec3 sunDir = glm::normalize(m_uniforms.sunDir);
	const glm::vec3 up = std::abs(sunDir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
	m_lightView = glm::lookAt(glm::vec3(0.0f), sunDir, up);

	glm::vec3 c = glm::vec3(m_lightView * glm::vec4(center, 1.0f));
	const float texelWorld = (2.0f * m_shadowRadius) / kShadowMapSize;
	c.x = std::floor(c.x / texelWorld) * texelWorld;
	c.y = std::floor(c.y / texelWorld) * texelWorld;
	m_shadowCenter = glm::vec2(c);

	const glm::mat4 lightProj = glm::orthoRH_ZO(
		c.x - m_shadowRadius, c.x + m_shadowRadius,
		c.y - m_shadowRadius, c.y + m_shadowRadius,
		-c.z - kShadowDepth, -c.z + kShadowDepth);

	m_uniforms.lightViewProj = lightProj * m_lightView;
	m_uniforms.shadowTexelSize = 1.0f / kShadowMapSize;
}

/*
* Specifies interface of resources that graphics pipeline can expect to recieve during execution
*/
void Renderer::createPipelineLayout()
{
	// create descriptor set layout (describes shape of descriptor set (type of bindings, num descriptors at each binding, stage flags))
	std::array<VkDescriptorSetLayoutBinding, 2> bindlessSetLayoutBindings
	{ {
		{.binding = TEXTURES, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, // binding 1 of descriptor set will be an array containing all textures
		.descriptorCount = kMaxResources, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
		{.binding = SHADOW_MAP, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
		.descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT },
	} };

	// create flags for each binding (each binding can be partially bound/updated after bind)
	std::array<VkDescriptorBindingFlags, 2> bindlessSetLayoutFlags
	{ {
		VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
		0,
	} };
	VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlags
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
		.bindingCount = static_cast<uint32_t>(bindlessSetLayoutBindings.size()),
		.pBindingFlags = bindlessSetLayoutFlags.data(),
	};

	// create descriptor set layout using binding descriptions and flags
	VkDescriptorSetLayoutCreateInfo bindlessSetLayoutCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.pNext = &bindingFlags,
		.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT, // descriptor sets must be created from pool with update after bind flag
		.bindingCount = static_cast<uint32_t>(bindlessSetLayoutBindings.size()),
		.pBindings = bindlessSetLayoutBindings.data(),
	};
	VK_CHECK(vkCreateDescriptorSetLayout(m_device->vk(), &bindlessSetLayoutCreateInfo, nullptr, &m_bindlessSetLayout),
		"Failed to create descriptor set layout");

	// create descriptor pool (allocates chunk of GPU memory which can then be suballocated to descriptor sets)
	std::array<VkDescriptorPoolSize, 1> descriptorPoolSizes
	{ {
		{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (kMaxResources + 1) * kFrames}, // textures array + shadow map 
	} }; 

	VkDescriptorPoolCreateInfo descriptorPoolCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT, // needs to be enabled for any sets that have update after bind
		.maxSets = kFrames, // specifies that across all maxSets sets there can be N descriptors
		.poolSizeCount = static_cast<uint32_t>(descriptorPoolSizes.size()),
		.pPoolSizes = descriptorPoolSizes.data(),
	};

	VK_CHECK(vkCreateDescriptorPool(m_device->vk(), &descriptorPoolCreateInfo, nullptr, &m_descriptorPool),
		"Failed to create descriptor pool");

	// PIPELINE LAYOUT
	// describes what descriptor sets (tables of descriptors + push constants) the pipeline can expect
	VkPushConstantRange pushConstantRange // represents data that will be placed directly into registers for shader access (?)
	{
		.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		.offset = 0,
		.size = sizeof(PushConstants)
	};

	std::array<VkDescriptorSetLayout, 1> descriptorSetLayouts{ m_bindlessSetLayout };
	VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = static_cast<uint32_t>(descriptorSetLayouts.size()),
		.pSetLayouts = descriptorSetLayouts.data(),
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushConstantRange
	};

	VK_CHECK(vkCreatePipelineLayout(m_device->vk(), &pipelineLayoutCreateInfo, nullptr, &m_graphicsPipelineLayout),
		"Failed to create geometry pipeline layout");
}

/*
* Binds actual resources to descriptor sets
*/
void Renderer::CreateDescriptorSets(const std::vector<GPUTexture>& textures)
{
	// allocate descriptor set from pool (contents are still uninitialized)
	std::array<VkDescriptorSetLayout, kFrames> layouts;
	layouts.fill(m_bindlessSetLayout);

	VkDescriptorSetAllocateInfo descriptorSetAllocateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = m_descriptorPool,
		.descriptorSetCount = kFrames, // allocate 2 descriptor sets (1 per frame)
		.pSetLayouts = layouts.data()
	};

	std::array<VkDescriptorSet, kFrames> sets;
	VK_CHECK(vkAllocateDescriptorSets(m_device->vk(), &descriptorSetAllocateInfo, sets.data()),
		"Failed to allocate descriptor set");

	for (uint32_t i = 0; i < kFrames; ++i)
	{
		m_frames[i].descriptorSet = sets[i]; // copy allocated descriptor set into frame structs
	}

	// write to each descriptor set for each frame
	for (uint32_t i = 0; i < kFrames; ++i)
	{
		VkDescriptorSet& descriptorSet = m_frames[i].descriptorSet;

		// write binding 0 with all textures
		std::vector<VkDescriptorImageInfo> imageInfos;
		imageInfos.reserve(textures.size());
		for (const auto& texture :textures)
		{
			VkDescriptorImageInfo imageInfo
			{
				.sampler = m_sampler,
				.imageView = texture.image.view(),
				.imageLayout = texture.image.layout(),
			};
			imageInfos.push_back(imageInfo);
		}
		VkWriteDescriptorSet textureWrite
		{
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstSet = descriptorSet,
			.dstBinding = TEXTURES,
			.dstArrayElement = 0,
			.descriptorCount = static_cast<uint32_t>(textures.size()),
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.pImageInfo = imageInfos.data()
		};

		// shadow map write
		VkDescriptorImageInfo shadowInfo
		{
			.sampler = m_shadowSampler,
			.imageView = m_shadowMap.view(),
			.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};
		VkWriteDescriptorSet shadowWrite
		{
			.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			.dstSet = descriptorSet,
			.dstBinding = SHADOW_MAP,
			.descriptorCount = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.pImageInfo = &shadowInfo,
		};

		// write all descriptors
		std::array<VkWriteDescriptorSet, 2> descriptorWrites = { textureWrite, shadowWrite };
		vkUpdateDescriptorSets(m_device->vk(), descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
	}
}

void Renderer::CreateDrawBuffers(const std::vector<GPUInstance>& instances)
{
	const std::vector<GPUMesh> meshes = m_assets->GetItems<GPUMesh>();
	m_meshCount = uint32_t(meshes.size());
	m_drawCount = m_meshCount * kMaxLods;
	m_instanceCount = uint32_t(instances.size());

	std::vector<uint32_t> perMesh(m_meshCount, 0);
	for (const GPUInstance& i : instances)
	{
		if (i.mesh != INVALID_MESH)
		{
			++perMesh[i.mesh];
		}
	}
	
	// create one indexed draw command pointing at an lod's indices for each lod
	std::vector<VkDrawIndexedIndirectCommand> cmds(m_drawCount, VkDrawIndexedIndirectCommand{}); // unused levels: all zero
	uint32_t offset = 0;
	for (uint32_t m = 0; m < m_meshCount; ++m)
	{
		for (uint32_t l = 0; l < meshes[m].lodCount; ++l)
		{
			cmds[m * kMaxLods + l] =
			{
				.indexCount = meshes[m].lodIndexCount[l],
				.instanceCount = 0,
				.firstIndex = meshes[m].lodFirstIndex[l],
				.vertexOffset = 0,
				.firstInstance = offset // start of area in instance buffer corresponding to this level's static range 
			};
			offset += perMesh[m]; // each level gets the same allocated static range based on number of instances that reference it
		}
	}
	const uint32_t visibleCount = offset; // visible count = numMeshes * levelsPerMesh

	// create template to be copied into frame draws
	BufferDesc drawTemplateDesc
	{
		.size = sizeof(VkDrawIndexedIndirectCommand) * m_drawCount,
		.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(VkDrawIndexedIndirectCommand)
	};
	m_drawTemplate = m_device->createBuffer(drawTemplateDesc, cmds.data());

	BufferDesc drawDesc
	{ 
		.size = sizeof(VkDrawIndexedIndirectCommand) * m_drawCount,
		.usage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
			 VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0, 
		.typeSize = sizeof(VkDrawIndexedIndirectCommand) };
	BufferDesc visDesc
	{ 
		.size = sizeof(uint32_t) * visibleCount,
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0, 
		.typeSize = sizeof(uint32_t) 
	};

	for (auto& f : m_frames)
	{
		f.cameraDraws = m_device->createBuffer(drawDesc);
		f.shadowDraws = m_device->createBuffer(drawDesc);
		f.cameraVisible = m_device->createBuffer(visDesc);
		f.shadowVisible = m_device->createBuffer(visDesc);
	}
}

void Renderer::GenerateTerrain(Handle<GPUMesh> terrainMesh)
{
	using namespace terrain;
	VkDevice device = m_device->vk();

	const GPUMesh* mesh = m_assets->Get(terrainMesh);

	// create heightfield (grid of heights mirroring vertices)
	BufferDesc heightfieldDesc
	{
		.size = sizeof(float) * kVerticesPerSide * kVerticesPerSide,
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0
	};
	m_heightfield = m_device->createBuffer(heightfieldDesc);

	// point shader at heightfield and terrain's slice of vertex buffer
	TerrainPushConstants pc
	{
		.vertices = mesh->vertexBuffer,
		.heights = bufferAddress(device, m_heightfield.vk()),
		.verticesPerSide = kVerticesPerSide,
		.triangleSize = kTriangleSize,
		.noiseScale = kNoiseScale,
		.amplitude = kAmplitude,
		.uvWorldSize = kUvWorldSize,
		.octaves = kOctaves,
		.lacunarity = kLacunarity,
		.gain = kGain,

		.dropletOffset = 0,
		.dropletCount = 0,
		.seed = 1337u,
		.lifetime = kDropletLifetime,
		.brushRadius = kBrushRadius,
		.inertia = kInertia,
		.capacityFactor = kCapacityFactor,
		.minCapacity = kMinCapacity,
		.erodeSpeed = kErodeSpeed,
		.depositSpeed = kDepositSpeed,
		.evaporateSpeed = kEvaporateSpeed,
		.gravity = kGravity,
		.initialWater = 1.0f,
		.initialSpeed = 1.0f,
	};

	// temporary command buffer from frame 0's pool
	VkCommandBufferAllocateInfo allocInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = m_frames[0].commandPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1
	};

	VkCommandBuffer cmd;
	VK_CHECK(vkAllocateCommandBuffers(device, &allocInfo, &cmd), "Failed to allocate terrain command buffer");

	beginCommandBuffer(cmd);

	// make sure resource manager upload has completed
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

	// HEIGHTFIELD GENERATION (PERLIN NOISE)

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_heightfieldPipeline);
	vkCmdPushConstants(cmd, m_computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	uint32_t groups = (kVerticesPerSide + 15) / 16; // block size (16, 16), integer ceil (n + s - 1) / s
	vkCmdDispatch(cmd, groups, groups, 1); // perform compute work

	// make sure compute work is finished and storage buffer writes are visible compute work
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

	// HYDRAULIC EROSION
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_hydraulicPipeline);
	for (uint32_t offset = 0; offset < kDropletCount; offset += kDropletsPerDispatch)
	{
		uint32_t batch[2] = 
		{ 
			offset, 
			std::min(kDropletsPerDispatch, kDropletCount - offset) 
		};

		vkCmdPushConstants(cmd, m_computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT,
			offsetof(TerrainPushConstants, dropletOffset), sizeof(batch), batch);
		vkCmdDispatch(cmd, (batch[1] + 63) / 64, 1, 1); // local_size_x = 64

		// next batch sees this batch's erosion
		memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
			VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
	}

	// TERRAIN BUILD
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_terrainBuildPipeline);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_terrainBuildPipelineLayout, 0, 1, &m_terrainBuildSet, 0, nullptr);
	vkCmdPushConstants(cmd, m_terrainBuildPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	vkCmdDispatch(cmd, groups, groups, 1);

	// compute shader write complete before any other stage reads
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
		VK_ACCESS_2_SHADER_READ_BIT);

	vkEndCommandBuffer(cmd);

	VkSubmitInfo submitInfo
	{
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &cmd
	};

	VK_CHECK(vkQueueSubmit(m_device->GetGraphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE), "Terrain submit failed");
	vkQueueWaitIdle(m_device->GetGraphicsQueue()); // one time wait for completion

	vkFreeCommandBuffers(device, m_frames[0].commandPool, 1, &cmd);
}

void Renderer::createPlacementPipeline()
{
	const VkDevice device = m_device->vk();

	// descriptor set layout
	std::array<VkDescriptorSetLayoutBinding, 2> placementLayoutBindings
	{ {
		{.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		.descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT},
		{.binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		.descriptorCount = kScatterAssetCount, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT },
	} };
	VkDescriptorSetLayoutCreateInfo setLayoutInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = placementLayoutBindings.size(),
		.pBindings = placementLayoutBindings.data(),
	};
	VK_CHECK(vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr, &m_scatterSetLayout),
		"Failed to create terrain build set layout");

	// pool + set
	VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 + kScatterAssetCount };
	VkDescriptorPoolCreateInfo poolInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = 1,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize,
	};
	VK_CHECK(vkCreateDescriptorPool(device, &poolInfo, nullptr, &m_scatterPool),
		"Failed to create terrain build pool");

	VkDescriptorSetAllocateInfo allocInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = m_scatterPool,
		.descriptorSetCount = 1,
		.pSetLayouts = &m_scatterSetLayout,
	};
	VK_CHECK(vkAllocateDescriptorSets(device, &allocInfo, &m_scatterSet),
		"Failed to allocate terrain build set");

	// pipeline layout (one layout for both density and points)
	VkPushConstantRange pushRange
	{
		VK_SHADER_STAGE_COMPUTE_BIT, 0,
		uint32_t(std::max(sizeof(DensityPushConstants), sizeof(PointPushConstants)))
	};
	VkPipelineLayoutCreateInfo layoutInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1,
		.pSetLayouts = &m_scatterSetLayout,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushRange,
	};
	VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &m_scatterPipelineLayout),
		"Failed to create terrain build pipeline layout");

	createComputePipeline(UNCLE_SHADER_DIR "density.spv", m_densityPipeline, m_scatterPipelineLayout);
	createComputePipeline(UNCLE_SHADER_DIR "points.spv", m_pointsPipeline, m_scatterPipelineLayout);

	// density map images + writes
	uint32_t terrainMapSize = terrain::kVerticesPerSide;
	for (uint32_t a = 0; a < kScatterAssetCount; ++a)
	{
		ImageDesc desc
		{
			.size = VkDeviceSize(terrainMapSize) * terrainMapSize, // 1 byte per texel
			.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
			.allocFlags = 0,
			.format = VK_FORMAT_R8_UNORM,
			.layout = VK_IMAGE_LAYOUT_GENERAL, // writable and sampleable
			.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
			.width = terrainMapSize,
			.height = terrainMapSize,
			.mipLevels = 1,
		};
		m_densityMaps.push_back(m_device->createImage(desc));
	}

	// points and counter buffer
	m_scatterPoints = m_device->createBuffer(BufferDesc
	{
			.size = sizeof(ScatterPoint) * kMaxScatterPoints, // maximum possible assets scattered
			.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
			.allocFlags = 0,
	});

	// counter buffer is just one atomic int
	m_scatterPointCount = m_device->createBuffer(BufferDesc
	{
			.size = sizeof(uint32_t),
			.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
			.allocFlags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT, // so we can read the count back
	});

	VkDescriptorImageInfo terrainInfo{ .imageView = m_terrainMap.view(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL };
	std::vector<VkDescriptorImageInfo> densityInfos;
	for (Image& image : m_densityMaps)
	{
		densityInfos.push_back({ .imageView = image.view(), .imageLayout = VK_IMAGE_LAYOUT_GENERAL });
	}

	VkWriteDescriptorSet writes[2]
	{
		{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = m_scatterSet, .dstBinding = 0,
		  .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .pImageInfo = &terrainInfo },
		{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = m_scatterSet, .dstBinding = 1,
		  .descriptorCount = kScatterAssetCount, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .pImageInfo = densityInfos.data() },
	};
	vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
}

void Renderer::GenerateScatterPoints()
{
	VkDevice device = m_device->vk();

	BufferDesc assetBufferDesc
	{
		.size = sizeof(ScatterAsset) * m_scatterAssets.size(),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(ScatterAsset)
	};
	m_scatterAssetBuffer = m_device->createBuffer(assetBufferDesc, m_scatterAssets.data());

	if (m_scatterSet == VK_NULL_HANDLE) createPlacementPipeline();

	using namespace terrain;
	const float terrainSize = float(kVerticesPerSide - 1) * kTriangleSize;

	VkCommandBufferAllocateInfo allocInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = m_frames[0].commandPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1
	};
	VkCommandBuffer cmd;
	VK_CHECK(vkAllocateCommandBuffers(device, &allocInfo, &cmd), "Failed to allocate scatter command buffer");
	beginCommandBuffer(cmd);

	// set counters to 0
	vkCmdFillBuffer(cmd, m_scatterPointCount.vk(), 0, sizeof(uint32_t), 0);
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

	// 1. create density maps
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_densityPipeline);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_scatterPipelineLayout, 0, 1, &m_scatterSet, 0, nullptr);
	const uint32_t mapGroups = (kVerticesPerSide + 15) / 16;
	for (uint32_t a = 0; a < kScatterAssetCount; ++a)
	{
		DensityPushConstants pc
		{
			.assets = bufferAddress(device, m_scatterAssetBuffer.vk()),
			.asset = a,
			.mapSize = kVerticesPerSide,
			.triangleSize = kTriangleSize,
			.maxHeight = terrain::kAmplitude, 
			.noiseScale = 1.0f / 40.0f, // 40m repeats
			.noiseAmount = 0.8f,
		};
		vkCmdPushConstants(cmd, m_scatterPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
		vkCmdDispatch(cmd, mapGroups, mapGroups, 1);
	}

	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);

	// 2. point generation
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pointsPipeline);
	for (uint32_t a = 0; a < kScatterAssetCount; ++a)
	{
		uint32_t gridSize = uint32_t(std::ceil(terrainSize / m_scatterAssets[a].spacing));
		PointPushConstants pc
		{
			.assets = bufferAddress(device, m_scatterAssetBuffer.vk()),
			.points = bufferAddress(device, m_scatterPoints.vk()),
			.counter = bufferAddress(device, m_scatterPointCount.vk()),
			.terrainOrigin = glm::vec2(-0.5f * terrainSize), // same origin placement uses
			.triangleSize = kTriangleSize,
			.mapSize = kVerticesPerSide,
			.asset = a,
			.gridSize = gridSize,
			.capacity = kMaxScatterPoints,
		};
		vkCmdPushConstants(cmd, m_scatterPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
		uint32_t groups = (gridSize + 7) / 8; // per asset dispatch on grid
		vkCmdDispatch(cmd, groups, groups, 1);
	}

	// finish compute shader writes before compute + host perform readback
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_HOST_BIT,
		VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_HOST_READ_BIT);

	vkEndCommandBuffer(cmd);

	VkSubmitInfo submitInfo
	{
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &cmd
	};

	VK_CHECK(vkQueueSubmit(m_device->GetGraphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE), "Points submit failed");
	vkQueueWaitIdle(m_device->GetGraphicsQueue()); // one time wait for completion (readback)

	vkFreeCommandBuffers(device, m_frames[0].commandPool, 1, &cmd);

	uint32_t count = *static_cast<uint32_t*>(m_scatterPointCount.map());
	m_scatterPointTotal = std::min(count, kMaxScatterPoints);
	std::printf("[scatter] %u points (%u dropped)\n", m_scatterPointTotal, count - m_scatterPointTotal);
}

void Renderer::SetEnvironment(uint32_t texture, float maxLod)
{
	m_uniforms.envTexture = texture;
	m_uniforms.envMaxLod = maxLod;
}

std::vector<GPUInstance> Renderer::SetLocalScatter(std::vector<ScatterAsset> assets, float radius, uint32_t firstSlot)
{
	std::vector<GPUInstance> slots;
	uint32_t cursor = firstSlot;

	for (auto& a : assets)
	{
		const uint32_t grid = uint32_t(std::ceil(2.0f * radius / a.spacing));
		a.firstSlot = cursor; // absolute slot in the main instance buffer
		a.capacity = grid * grid; // one slot per cell
		cursor += a.capacity;
		m_localGrid.push_back(grid);

		// placeholders with the right mesh
		slots.insert(slots.end(), a.capacity, GPUInstance{ glm::mat4(1.0f), a.mesh, a.material, 0, 0 });
	}

	BufferDesc desc
	{
		.size = sizeof(ScatterAsset) * assets.size(),
		.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = 0,
		.typeSize = sizeof(ScatterAsset)
	};
	m_localAssetBuffer = m_device->createBuffer(desc, assets.data());
	m_localScatter = std::move(assets);
	return slots;
}

static constexpr uint32_t kMaxPerAsset = 500'000;
static uint32_t gridSizeFor(float spacing) { return uint32_t(std::ceil(terrain::kSize / spacing)); }

// calculate capacity required for instance buffer
static uint32_t ReserveSlots(std::vector<ScatterAsset>& scatter)
{
	uint32_t cursor = 0;
	for (auto& asset : scatter)
	{
		uint32_t grid = gridSizeFor(asset.spacing);
		asset.capacity = std::min(kMaxPerAsset, grid * grid);
		asset.firstSlot = cursor;
		cursor += asset.capacity;
	}
	return cursor;
}

// creates a CPU readable buffer of instances based on rules
std::vector<GPUInstance> Renderer::PlaceAssets(std::vector<ScatterAsset> scatter)
{
	m_scatterAssets = std::move(scatter);
	kScatterAssetCount = static_cast<uint32_t>(m_scatterAssets.size());
	GenerateScatterPoints();
	return {};
}

/*
* Creates pipeline object that GPU will execute when encountering the vkCmdDraw series
*/
void Renderer::createGraphicsPipeline()
{
	// SHADER MODULES
	// create shader modules (objects wrapping glsl, hlsl, slang code to be converted to spv representation)
	enum ShaderStages
	{
		VERTEX,
		FRAGMENT
	};
	auto vertexModule = createShaderModule(UNCLE_SHADER_DIR "vert.spv");
	auto fragmentModule = createShaderModule(UNCLE_SHADER_DIR "frag.spv");

	// SHADER STAGE SETUP
	// declares shader stage information (entry points, stages)
	const char* entryPoint{ "main" };
	std::array<VkPipelineShaderStageCreateInfo, 2> shaderStageCreateInfos
	{ {
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertexModule,
			.pName = entryPoint
		},
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = fragmentModule,
			.pName = entryPoint
		},
	} };

	// DYNAMIC STATE
	// determines dynamic states (states not baked into pipeline but set at command buffer record time)
	std::array<VkDynamicState, 2> dynamicStates =
	{
		VK_DYNAMIC_STATE_VIEWPORT, // we want framebuffer to be able to be resized
		VK_DYNAMIC_STATE_SCISSOR
	};

	VkPipelineDynamicStateCreateInfo dynamicState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};

	// VERTEX INPUT STATE (NULLIFIED)
	VkPipelineVertexInputStateCreateInfo vertexInputState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = 0,
		.vertexAttributeDescriptionCount = 0
	};

	// COLOR BLEND STATE
	// determines color blend operations for render outputs
	VkPipelineColorBlendAttachmentState colorBlendAttachment // describes single color output
	{
		.blendEnable = VK_FALSE,
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
			VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
	};

	VkPipelineColorBlendStateCreateInfo colorBlendState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.logicOpEnable = VK_FALSE, // blend disabled (fragment output replaces existing pixel)
		.attachmentCount = 1,
		.pAttachments = &colorBlendAttachment
	};

	// DEPTH STENCIL STATE
	// determines depth and stencil writing operations
	VkPipelineDepthStencilStateCreateInfo depthStencilState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
		.depthTestEnable = VK_TRUE,
		.depthWriteEnable = VK_TRUE,
		.depthCompareOp = VK_COMPARE_OP_LESS,
		.depthBoundsTestEnable = VK_FALSE,
		.stencilTestEnable = VK_FALSE
	};

	// MULTISAMPLE STATE
	// determines antialiasing settings
	VkPipelineMultisampleStateCreateInfo multisampleState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
		.sampleShadingEnable = VK_FALSE
	};

	// RASTERIZATION STATE
	// determines fixed function rasterization settings
	VkPipelineRasterizationStateCreateInfo rasterizationState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.depthClampEnable = VK_FALSE, // controls whether to clamp fragmetn's depth values
		.rasterizerDiscardEnable = VK_FALSE, // controls whether primitives are discard immediately before rasterization stage
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_BACK_BIT, // controls triangle facing direction for primitve culling
		.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, // controls which direction determines front orientation
		.depthBiasEnable = VK_FALSE, // controls whether to bias fragment depth values
		.lineWidth = 1.0f
	};

	// VIEWPORT STATE
	// viewport determines region of frambebuffer to render into
	// scissor determines region to actually write pixels into
	VkPipelineViewportStateCreateInfo viewportState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
		// pViewports and pScissors omitted for dynamic state
	};

	// INPUT ASSEMBLY STATE

	// input assembly state (how to interpret vertex stream as primitives)
	VkPipelineInputAssemblyStateCreateInfo inputAssemblyState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, // each separate pair of 3 vertices is a triangle
	};

	// can just specify rendering attachment format during pipeline creation rather than renderpasses with dynamic rendering
	VkPipelineRenderingCreateInfo renderingAttachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &m_swapchain.GetInfo().surfaceFormat.format,
		.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT, // TODO: query swapchain
	};

	VkGraphicsPipelineCreateInfo pipelineInfo
	{
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.pNext = &renderingAttachmentInfo, // dynamic rendering
		.stageCount = static_cast<uint32_t>(shaderStageCreateInfos.size()),
		.pStages = shaderStageCreateInfos.data(),
		.pVertexInputState = &vertexInputState,
		.pInputAssemblyState = &inputAssemblyState,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pDepthStencilState = &depthStencilState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState, // set dynamic viewport and scissor settings
		.layout = m_graphicsPipelineLayout,
		.renderPass = VK_NULL_HANDLE, // must be set to null for dynamic rendering
		.subpass = 0
	};

	VK_CHECK(vkCreateGraphicsPipelines(m_device->vk(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_graphicsPipeline),
		"Failed to create graphics pipeline");

	// destroy shader modules
	vkDestroyShaderModule(m_device->vk(), vertexModule, nullptr);
	vkDestroyShaderModule(m_device->vk(), fragmentModule, nullptr);
}

void Renderer::createSkyPipeline()
{
	// SHADER MODULES
// create shader modules (objects wrapping glsl, hlsl, slang code to be converted to spv representation)
	enum ShaderStages
	{
		VERTEX,
		FRAGMENT
	};
	auto vertexModule = createShaderModule(UNCLE_SHADER_DIR "sky_vert.spv");
	auto fragmentModule = createShaderModule(UNCLE_SHADER_DIR "sky_frag.spv");

	// SHADER STAGE SETUP
	// declares shader stage information (entry points, stages)
	const char* entryPoint{ "main" };
	std::array<VkPipelineShaderStageCreateInfo, 2> shaderStageCreateInfos
	{ {
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertexModule,
			.pName = entryPoint
		},
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = fragmentModule,
			.pName = entryPoint
		},
	} };

	// DYNAMIC STATE
	// determines dynamic states (states not baked into pipeline but set at command buffer record time)
	std::array<VkDynamicState, 2> dynamicStates =
	{
		VK_DYNAMIC_STATE_VIEWPORT, // we want framebuffer to be able to be resized
		VK_DYNAMIC_STATE_SCISSOR
	};

	VkPipelineDynamicStateCreateInfo dynamicState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};

	// VERTEX INPUT STATE (NULLIFIED)
	VkPipelineVertexInputStateCreateInfo vertexInputState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = 0,
		.vertexAttributeDescriptionCount = 0
	};

	// COLOR BLEND STATE
	// determines color blend operations for render outputs
	VkPipelineColorBlendAttachmentState colorBlendAttachment // describes single color output
	{
		.blendEnable = VK_FALSE,
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
			VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
	};

	VkPipelineColorBlendStateCreateInfo colorBlendState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.logicOpEnable = VK_FALSE, // blend disabled (fragment output replaces existing pixel)
		.attachmentCount = 1,
		.pAttachments = &colorBlendAttachment
	};

	// DEPTH STENCIL STATE
	// determines depth and stencil writing operations
	VkPipelineDepthStencilStateCreateInfo depthStencilState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
		.depthTestEnable = VK_TRUE,
		.depthWriteEnable = VK_FALSE, // sky never writes depth
		.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL, // passes only at depth 1.0 (nothing drawn there)
		.depthBoundsTestEnable = VK_FALSE,
		.stencilTestEnable = VK_FALSE
	};

	// MULTISAMPLE STATE
	// determines antialiasing settings
	VkPipelineMultisampleStateCreateInfo multisampleState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
		.sampleShadingEnable = VK_FALSE
	};

	// RASTERIZATION STATE
	// determines fixed function rasterization settings
	VkPipelineRasterizationStateCreateInfo rasterizationState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.depthClampEnable = VK_FALSE, // controls whether to clamp fragmetn's depth values
		.rasterizerDiscardEnable = VK_FALSE, // controls whether primitives are discard immediately before rasterization stage
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_NONE, // controls triangle facing direction for primitve culling
		.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, // controls which direction determines front orientation
		.depthBiasEnable = VK_FALSE, // controls whether to bias fragment depth values
		.lineWidth = 1.0f
	};

	// VIEWPORT STATE
	// viewport determines region of frambebuffer to render into
	// scissor determines region to actually write pixels into
	VkPipelineViewportStateCreateInfo viewportState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
		// pViewports and pScissors omitted for dynamic state
	};

	// INPUT ASSEMBLY STATE

	// input assembly state (how to interpret vertex stream as primitives)
	VkPipelineInputAssemblyStateCreateInfo inputAssemblyState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, // each separate pair of 3 vertices is a triangle
	};

	// can just specify rendering attachment format during pipeline creation rather than renderpasses with dynamic rendering
	VkPipelineRenderingCreateInfo renderingAttachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &m_swapchain.GetInfo().surfaceFormat.format,
		.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT, // TODO: query swapchain
	};

	VkGraphicsPipelineCreateInfo pipelineInfo
	{
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.pNext = &renderingAttachmentInfo, // dynamic rendering
		.stageCount = static_cast<uint32_t>(shaderStageCreateInfos.size()),
		.pStages = shaderStageCreateInfos.data(),
		.pVertexInputState = &vertexInputState,
		.pInputAssemblyState = &inputAssemblyState,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pDepthStencilState = &depthStencilState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState, // set dynamic viewport and scissor settings
		.layout = m_graphicsPipelineLayout,
		.renderPass = VK_NULL_HANDLE, // must be set to null for dynamic rendering
		.subpass = 0
	};

	VK_CHECK(vkCreateGraphicsPipelines(m_device->vk(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_skyPipeline),
		"Failed to create graphics pipeline");

	// destroy shader modules
	vkDestroyShaderModule(m_device->vk(), vertexModule, nullptr);
	vkDestroyShaderModule(m_device->vk(), fragmentModule, nullptr);
}

void Renderer::createShadowPipeline()
{
	// SHADER MODULES
// create shader modules (objects wrapping glsl, hlsl, slang code to be converted to spv representation)
	enum ShaderStages
	{
		VERTEX,
	};
	auto vertexModule = createShaderModule(UNCLE_SHADER_DIR "shadow.spv");

	// SHADER STAGE SETUP
	// declares shader stage information (entry points, stages)
	const char* entryPoint{ "main" };
	std::array<VkPipelineShaderStageCreateInfo, 1> shaderStageCreateInfos
	{ {
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vertexModule,
			.pName = entryPoint
		},
	} };

	// DYNAMIC STATE
	// determines dynamic states (states not baked into pipeline but set at command buffer record time)
	std::array<VkDynamicState, 2> dynamicStates =
	{
		VK_DYNAMIC_STATE_VIEWPORT, // we want framebuffer to be able to be resized
		VK_DYNAMIC_STATE_SCISSOR
	};

	VkPipelineDynamicStateCreateInfo dynamicState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};

	// VERTEX INPUT STATE (NULLIFIED)
	VkPipelineVertexInputStateCreateInfo vertexInputState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = 0,
		.vertexAttributeDescriptionCount = 0
	};

	// COLOR BLEND STATE
	// determines color blend operations for render outputs
	VkPipelineColorBlendAttachmentState colorBlendAttachment // describes single color output
	{
		.blendEnable = VK_FALSE,
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
			VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
	};

	VkPipelineColorBlendStateCreateInfo colorBlendState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.logicOpEnable = VK_FALSE, // blend disabled (fragment output replaces existing pixel)
		.attachmentCount = 0,
		.pAttachments = &colorBlendAttachment
	};

	// DEPTH STENCIL STATE
	// determines depth and stencil writing operations
	VkPipelineDepthStencilStateCreateInfo depthStencilState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
		.depthTestEnable = VK_TRUE,
		.depthWriteEnable = VK_TRUE,
		.depthCompareOp = VK_COMPARE_OP_LESS,
		.depthBoundsTestEnable = VK_FALSE,
		.stencilTestEnable = VK_FALSE
	};

	// MULTISAMPLE STATE
	// determines antialiasing settings
	VkPipelineMultisampleStateCreateInfo multisampleState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
		.sampleShadingEnable = VK_FALSE
	};

	// RASTERIZATION STATE
	// determines fixed function rasterization settings
	VkPipelineRasterizationStateCreateInfo rasterizationState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.depthClampEnable = VK_TRUE, // controls whether to clamp fragmetn's depth values
		.rasterizerDiscardEnable = VK_FALSE, // controls whether primitives are discard immediately before rasterization stage
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_BACK_BIT, // controls triangle facing direction for primitve culling
		.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, // controls which direction determines front orientation
		.depthBiasEnable = VK_TRUE, // controls whether to bias fragment depth values
		.depthBiasConstantFactor = 1.25f,
		.depthBiasSlopeFactor = 1.75f,
		.lineWidth = 1.0f
	};

	// VIEWPORT STATE
	// viewport determines region of frambebuffer to render into
	// scissor determines region to actually write pixels into
	VkPipelineViewportStateCreateInfo viewportState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
		// pViewports and pScissors omitted for dynamic state
	};

	// INPUT ASSEMBLY STATE

	// input assembly state (how to interpret vertex stream as primitives)
	VkPipelineInputAssemblyStateCreateInfo inputAssemblyState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, // each separate pair of 3 vertices is a triangle
	};

	// can just specify rendering attachment format during pipeline creation rather than renderpasses with dynamic rendering
	VkPipelineRenderingCreateInfo renderingAttachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount = 0,
		.pColorAttachmentFormats = &m_swapchain.GetInfo().surfaceFormat.format,
		.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT, // TODO: query swapchain
	};

	VkGraphicsPipelineCreateInfo pipelineInfo
	{
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.pNext = &renderingAttachmentInfo, // dynamic rendering
		.stageCount = static_cast<uint32_t>(shaderStageCreateInfos.size()),
		.pStages = shaderStageCreateInfos.data(),
		.pVertexInputState = &vertexInputState,
		.pInputAssemblyState = &inputAssemblyState,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pDepthStencilState = &depthStencilState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState, // set dynamic viewport and scissor settings
		.layout = m_graphicsPipelineLayout,
		.renderPass = VK_NULL_HANDLE, // must be set to null for dynamic rendering
		.subpass = 0
	};

	VK_CHECK(vkCreateGraphicsPipelines(m_device->vk(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_shadowPipeline),
		"Failed to create graphics pipeline");

	// destroy shader modules
	vkDestroyShaderModule(m_device->vk(), vertexModule, nullptr);
}

void Renderer::createComputePipelines()
{
	VkPushConstantRange pushConstantRange
	{
		.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
		.offset = 0,
		.size = sizeof(TerrainPushConstants)
	};

	VkPipelineLayoutCreateInfo layoutCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushConstantRange,
	};

	vkCreatePipelineLayout(m_device->vk(), &layoutCreateInfo, nullptr, &m_computePipelineLayout);

	const std::string dir = UNCLE_SHADER_DIR;
	createComputePipeline(dir + "heightfield.spv", m_heightfieldPipeline, m_computePipelineLayout);
	createComputePipeline(dir + "hydraulic.spv", m_hydraulicPipeline, m_computePipelineLayout);
	createComputePipeline(dir + "place.spv", m_placementPipeline, m_computePipelineLayout);

	// culling pipeline
	VkPushConstantRange cullRange
	{ 
		VK_SHADER_STAGE_COMPUTE_BIT, 
		0, 
		sizeof(CullPushConstants) 
	};
	VkPipelineLayoutCreateInfo cullLayoutInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &cullRange,
	};
	VK_CHECK(vkCreatePipelineLayout(m_device->vk(), &cullLayoutInfo, nullptr, &m_cullPipelineLayout),
		"Failed to create cull pipeline layout");
	createComputePipeline(dir + "cull.spv", m_cullPipeline, m_cullPipelineLayout);
}

void Renderer::createTerrainBuildPipeline()
{
	const VkDevice device = m_device->vk();

	// descriptor set layout
	VkDescriptorSetLayoutBinding binding
	{
		.binding = 0,
		.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		.descriptorCount = 1,
		.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
	};
	VkDescriptorSetLayoutCreateInfo setLayoutInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = 1,
		.pBindings = &binding,
	};
	VK_CHECK(vkCreateDescriptorSetLayout(device, &setLayoutInfo, nullptr, &m_terrainBuildSetLayout),
		"Failed to create terrain build set layout");

	// pool + set
	VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 };
	VkDescriptorPoolCreateInfo poolInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = 1,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize,
	};
	VK_CHECK(vkCreateDescriptorPool(device, &poolInfo, nullptr, &m_terrainBuildPool),
		"Failed to create terrain build pool");

	VkDescriptorSetAllocateInfo allocInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = m_terrainBuildPool,
		.descriptorSetCount = 1,
		.pSetLayouts = &m_terrainBuildSetLayout,
	};
	VK_CHECK(vkAllocateDescriptorSets(device, &allocInfo, &m_terrainBuildSet),
		"Failed to allocate terrain build set");

	// pipeline layout
	VkPushConstantRange pushRange{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(TerrainPushConstants) };
	VkPipelineLayoutCreateInfo layoutInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1,
		.pSetLayouts = &m_terrainBuildSetLayout,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushRange,
	};
	VK_CHECK(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &m_terrainBuildPipelineLayout),
		"Failed to create terrain build pipeline layout");

	createComputePipeline(UNCLE_SHADER_DIR "terrainbuild.spv", m_terrainBuildPipeline, m_terrainBuildPipelineLayout);

	// terrain map image + write
	uint32_t terrainMapSize = terrain::kVerticesPerSide;
	ImageDesc imageDesc
	{
		.size = VkDeviceSize(terrainMapSize) * terrainMapSize * 16, // RGBA32F = 16 bytes
		.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = VK_FORMAT_R32G32B32A32_SFLOAT,
		.layout = VK_IMAGE_LAYOUT_GENERAL, // writable and sampleable
		.aspect = VK_IMAGE_ASPECT_COLOR_BIT,
		.width = terrainMapSize,
		.height = terrainMapSize,
		.mipLevels = 1,
	};
	m_terrainMap = m_device->createImage(imageDesc);

	VkDescriptorImageInfo imageInfo
	{
		.imageView = m_terrainMap.view(),
		.imageLayout = VK_IMAGE_LAYOUT_GENERAL,
	};
	VkWriteDescriptorSet write
	{
		.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		.dstSet = m_terrainBuildSet,
		.dstBinding = 0,
		.descriptorCount = 1,
		.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
		.pImageInfo = &imageInfo,
	};
	vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

void Renderer::createComputePipeline(std::string filePath, VkPipeline& pipeline, VkPipelineLayout layout)
{
	auto computeModule = createShaderModule(filePath);

	VkComputePipelineCreateInfo pipelineCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
		.stage =
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_COMPUTE_BIT,
			.module = computeModule,
			.pName = "main"
		},
		.layout = layout
	};
	vkCreateComputePipelines(m_device->vk(), VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &pipeline);

	vkDestroyShaderModule(m_device->vk(), computeModule, nullptr);
}

void Renderer::createRenderingObjects()
{
	// create uniform buffer object
	BufferDesc uniformBufferDesc
	{
		.size = sizeof(FrameUniforms),
		.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
		.allocFlags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
			VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
	};

	// create empty uniform buffer for each frame to be updated each render loop pass
	for (uint32_t i = 0; i < kFrames; ++i)
	{
		m_frames[i].uniformBuffer = m_device->createBuffer(uniformBufferDesc); 
	}
	
	// create default sampler
	VkSamplerCreateInfo samplerInfo
	{
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.mipLodBias = 0.0f,
		.anisotropyEnable = VK_TRUE, // TODO: query max anisotropy
		.maxAnisotropy = 16.0f,
		.compareEnable = VK_FALSE,
		.compareOp = VK_COMPARE_OP_ALWAYS,
		.minLod = 0.0f,
		.maxLod = VK_LOD_CLAMP_NONE,
		.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
		.unnormalizedCoordinates = VK_FALSE
	};
	VK_CHECK(vkCreateSampler(m_device->vk(), &samplerInfo, nullptr, &m_sampler), 
		"Failed to create sampler");

	// create depth image render attacheent
	const VkExtent2D extent = m_swapchain.GetInfo().extent;
	const VkFormat depthFormat = VK_FORMAT_D32_SFLOAT; // TODO: query instead of hardcoding
	ImageDesc depthImageDesc
	{
		.size = static_cast<VkDeviceSize>(extent.width) * static_cast<VkDeviceSize>(extent.height) * sizeof(float),
		.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
		.allocFlags = 0,
		.format = depthFormat,
		.layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
		.width = extent.width,
		.height = extent.height
	};
	m_depthImage = m_device->createImage(depthImageDesc);

	// create shadow map
	ImageDesc shadowMapDesc
	{
		.size = VkDeviceSize(kShadowMapSize) * kShadowMapSize * sizeof(float),
		.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		.allocFlags = 0,
		.format = VK_FORMAT_D32_SFLOAT,
		.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.aspect = VK_IMAGE_ASPECT_DEPTH_BIT,
		.width = kShadowMapSize,
		.height = kShadowMapSize,
	};
	m_shadowMap = m_device->createImage(shadowMapDesc);

	VkSamplerCreateInfo shadowSamplerInfo
	{
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
		.compareEnable = VK_TRUE,
		.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
		.minLod = 0.0f,
		.maxLod = 0.0f,
		.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE, // outside the map = lit
	};
	VK_CHECK(vkCreateSampler(m_device->vk(), &shadowSamplerInfo, nullptr, &m_shadowSampler), "Failed to create shadow sampler");
}

/*
* Creates all synchronization primitives necessary for rendering
*/
void Renderer::createSynchronizationObjects()
{
	// create render loop execution and synchronization objects
	VkCommandPoolCreateInfo commandPoolInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, // indicates that command buffers allocated from pool will be reset
		.queueFamilyIndex = m_device->GetPhysicalDeviceInfo().queueFamilyIndices.graphics.value(),
	};
	VkCommandBufferAllocateInfo commandBufferAllocInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1
	};
	VkFenceCreateInfo fenceCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
		.flags = VK_FENCE_CREATE_SIGNALED_BIT // allow fence to be used immediately
	};
	VkSemaphoreCreateInfo semaphoreCreateInfo{ .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };

	// m_frames.resize(kFrames); resized in Init() instead now
	for (uint32_t i = 0; i < kFrames; ++i)
	{
		// create per frame command pools and allocate command buffers
		Frame& frame = m_frames[i];
		vkCreateCommandPool(m_device->vk(), &commandPoolInfo, nullptr, &frame.commandPool);
		commandBufferAllocInfo.commandPool = frame.commandPool;
		vkAllocateCommandBuffers(m_device->vk(), &commandBufferAllocInfo, &frame.commandBuffer);

		// create per-frame semaphores and fences
		vkCreateFence(m_device->vk(), &fenceCreateInfo, nullptr, &frame.fence);
		vkCreateSemaphore(m_device->vk(), &semaphoreCreateInfo, nullptr, &frame.imageAcquiredSemaphore);
	}

	m_renderFinishedSemaphores.resize(m_swapchain.GetInfo().imageCount);
	for (uint32_t i = 0; i < m_swapchain.GetInfo().imageCount; ++i)
	{
		// create per-image render finished semaphores
		vkCreateSemaphore(m_device->vk(), &semaphoreCreateInfo, nullptr, &m_renderFinishedSemaphores[i]);
	}
}

namespace
{
	// Gribb–Hartmann plane extraction
	// glm is column-major so rows come from glm::row
	std::array<glm::vec4, 6> extractPlanes(const glm::mat4& matrix)
	{
		const glm::vec4 r0 = glm::row(matrix, 0);
		const glm::vec4 r1 = glm::row(matrix, 1);
		const glm::vec4 r2 = glm::row(matrix, 2);
		const glm::vec4 r3 = glm::row(matrix, 3);

		std::array<glm::vec4, 6> planes // each vec4 is Gribb-Hartmann a, b, c, d coefficients
		{ 
			r3 + r0, 
			r3 - r0, 
			r3 + r1, 
			r3 - r1, 
			r3 + r2, 
			r3 - r2 
		};

		for (auto& p : planes) p /= glm::length(glm::vec3(p)); // normalize so distances are in world units
		return planes;
	}

}

void Renderer::cull(VkCommandBuffer cmd)
{
	Frame& frame = m_frames[m_currentFrame];
	const VkDevice device = m_device->vk();
	const VkDeviceSize drawBytes = sizeof(VkDrawIndexedIndirectCommand) * m_drawCount;

	// reset instanceCounts by copying template into camera and shadow draws
	VkBufferCopy region{ 0, 0, drawBytes };
	vkCmdCopyBuffer(cmd, m_drawTemplate.vk(), frame.cameraDraws.vk(), 1, &region);
	vkCmdCopyBuffer(cmd, m_drawTemplate.vk(), frame.shadowDraws.vk(), 1, &region);

	// make sure writes are flushed before compute work
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_cullPipeline);

	CullPushConstants pc
	{
		.meshes = bufferAddress(device, m_assets->GetMeshBuffer().vk()),
		.instances = bufferAddress(device, m_assets->GetInstanceBuffer().vk()),
		.draws = bufferAddress(device, frame.cameraDraws.vk()),
		.visible = bufferAddress(device, frame.cameraVisible.vk()),
		.cameraPos = m_uniforms.cameraPos,
		.maxDistance = kDrawDistance,
		.instanceCount = m_instanceCount,
		.planeMask = 0x3F,
		.lodDistances = kLodDistances,
		.lodBias = 0
	};
	const uint32_t groups = (m_instanceCount + 63) / 64; // 64 local

	// camera: all 6 planes + draw distance
	auto camPlanes = extractPlanes(m_uniforms.proj * m_uniforms.view);
	std::copy(camPlanes.begin(), camPlanes.end(), pc.planes);

	vkCmdPushConstants(cmd, m_cullPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	vkCmdDispatch(cmd, groups, 1, 1);

	// sun: light box sides
	auto lightPlanes = extractPlanes(m_uniforms.lightViewProj);
	std::copy(lightPlanes.begin(), lightPlanes.end(), pc.planes);

	pc.draws = bufferAddress(device, frame.shadowDraws.vk());
	pc.visible = bufferAddress(device, frame.shadowVisible.vk());
	pc.maxDistance = 0.0f; 
	pc.planeMask = 0x2F;
	pc.lodBias = 1;

	vkCmdPushConstants(cmd, m_cullPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	vkCmdDispatch(cmd, groups, 1, 1);

	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
		VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT);
}

/*
* Conduct render loop (synchronization between CPU, GPU and presentation engine)
*/
void Renderer::Render()
{
	Frame& frame = m_frames[m_currentFrame];
	vkWaitForFences(m_device->vk(), 1, &frame.fence, VK_TRUE, UINT64_MAX); // wait until commands from frame slot are done executing before writing more to command buffer

	// acquire image from swapchain and signal frame's image acquired semaphore when acquired to signal that commands can begin executing
	// in the meantime we will record a command buffer and have it wait until the image acquired semaphore has been signaled
	uint32_t imageIndex;
	VkResult result = vkAcquireNextImageKHR(m_device->vk(), m_swapchain.vk(), UINT64_MAX, frame.imageAcquiredSemaphore, nullptr, &imageIndex);
	
	// if swapchain is out of date recreate swapchain and return
	if (result == VK_ERROR_OUT_OF_DATE_KHR)
	{
		m_swapchain.Resize();
		return;
	}
	vkResetFences(m_device->vk(), 1, &frame.fence); // consume wait and begin writing commands to frame command buffer

	vkResetCommandBuffer(frame.commandBuffer, 0);
	beginCommandBuffer(frame.commandBuffer); // begin recording commands

	// local scatter update
	updateLocalScatter(frame.commandBuffer);

	// culling
	cull(frame.commandBuffer);

	// copy into frame's uniform buffer
	// Note: at this point the commands from the this frame slot have finished executing thus we will not be writing to memory in use by GPU
	std::memcpy(frame.uniformBuffer.map(), &m_uniforms, sizeof(FrameUniforms)); 

	execute(frame.commandBuffer, imageIndex); // DRAW CALL COMMANDS

	vkEndCommandBuffer(frame.commandBuffer); // stop recording commands

	// submit commands to graphics queue
	VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submitInfo
	{
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &frame.imageAcquiredSemaphore, // wait until image has been acquired before beginning execution of commands
		.pWaitDstStageMask = &waitStage, // where the gpu must stall to wait for semaphore (other work can continue)
		.commandBufferCount = 1,
		.pCommandBuffers = &frame.commandBuffer,
		.signalSemaphoreCount = 1,
		.pSignalSemaphores = &m_renderFinishedSemaphores[imageIndex] // signal that render has completed after executing all commands
	};
	VK_CHECK(vkQueueSubmit(m_device->GetGraphicsQueue(), 1, &submitInfo, frame.fence),
		"Queue submission failed"); // also signal frame fence when commands have finished executing
	
	// submit to presentation engine (swapchain)
	VkResult presentResult;
	VkPresentInfoKHR presentInfo
	{
		.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &m_renderFinishedSemaphores[imageIndex], // wait until render has been completed before presenting
		.swapchainCount = 1,
		.pSwapchains = &m_swapchain.vk(),
		.pImageIndices = &imageIndex,
		.pResults = &presentResult
	};

	result = vkQueuePresentKHR(m_device->GetGraphicsQueue(), &presentInfo);
	if ((result == VK_SUBOPTIMAL_KHR) || (result == VK_ERROR_OUT_OF_DATE_KHR))
	{
		m_swapchain.Resize();
	}
	/*
	 * NOTE: we need per image semaphores because each frame only knows when its commands have finished executing
	 * not when presentation engine consumes signal. Let's say we have 2 frames and 3 images. Frame 0:
	 * acquires image 0 and signals semaphore[0], presentation engine waits on semaphore[0]. Then Frame 2: acquires
	 * image 2 and signals semaphore[0]. But there is no guarantee that the presentation engine has consumed semaphore[0],
	 * and we can't signal a semaphore in a signaled state, leading to an error. With per image semaphores, the fact that
	 * we get an index means that we know that the semaphore[imageIndex] is valid and can be signaled again, otherwise we have no
	 * guarantee.
	 */

	// increment frame
	m_currentFrame = (m_currentFrame + 1) % kFrames;
}

/*
* Fill command buffer with rendering commands
*/
void Renderer::execute(VkCommandBuffer& cmd, uint32_t imageIndex)
{
	const VkDevice device = m_device->vk();
	Frame& frame = m_frames[m_currentFrame];

	PushConstants pc
	{
		.meshes = bufferAddress(device, m_assets->GetMeshBuffer().vk()),
		.materials = bufferAddress(device, m_assets->GetMaterialBuffer().vk()),
		.instances = bufferAddress(device, m_assets->GetInstanceBuffer().vk()), // static, all instances
		.frame = bufferAddress(device, frame.uniformBuffer.vk()),
		.terrain = bufferAddress(device, m_assets->GetTerrainBuffer().vk()),
	};
	
	// describe which specific resources will implement the descriptor set layout interface
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_graphicsPipelineLayout,
		0, 1, &m_frames[m_currentFrame].descriptorSet, 0, nullptr);

	// 1. Shadow Pass
	shadowPass(cmd, pc);

	// 2. Main Pass
	VkImage image = m_swapchain.GetImage(imageIndex);
	VkImageView imageView = m_swapchain.GetImageView(imageIndex);

	// transition image from undefined state to color attachment output optimal
	// Note: need explicit image barrier here since undefined layout transition waits until top of bit but this instills race condition
	// with vkAcquireImage which reads the image thus rather wait until color attachment output bit before transitioning image
	VkImageMemoryBarrier2 imageBarrier
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
		.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
		.srcAccessMask = VK_ACCESS_2_NONE,
		.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, // color attachment output stage cannot begin until transition has occurred
		.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, // ensure that rop output writes occur only after image has been transitioned
		.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, // don't care about contents
		.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.image = image,
		.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
	};
	VkDependencyInfo dependencyInfo
	{
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.imageMemoryBarrierCount = 1,
		.pImageMemoryBarriers = &imageBarrier
	};
	vkCmdPipelineBarrier2(cmd, &dependencyInfo); // transition image from UNDEFINED to COLOR ATTACHMENT

	// begin dynamic rendering (describe rendering attachments at draw time)
	VkRenderingAttachmentInfo attachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
		.imageView = imageView,
		.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, // fill attachment with clear value before rendering begins
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE, // write rendered contents to memory for later usage (like for presentation)
		.clearValue = {.color = {.float32 = { 0.0f, 0.0f, 0.0f, 1.0f } } },
	};

	VkRenderingAttachmentInfo depthAttachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
		.imageView = m_depthImage.view(),
		.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
		.clearValue = {.depthStencil = {.depth = 1.0, .stencil = 0}}
	};

	VkExtent2D extent = m_swapchain.GetInfo().extent;
	VkRenderingInfo renderingInfo
	{
		.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
		.renderArea = {.offset = { 0, 0 }, .extent = extent },
		.layerCount = 1,
		.colorAttachmentCount = 1,
		.pColorAttachments = &attachmentInfo,
		.pDepthAttachment = &depthAttachmentInfo
	};
	vkCmdBeginRendering(cmd, &renderingInfo);

	// set dynamic state (viewport and scissor)
	VkViewport viewport
	{
		.x = 0.0f,
		.y = 0.0f,
		.width = static_cast<float>(extent.width),
		.height = static_cast<float>(extent.height),
		.minDepth = 0.0f,
		.maxDepth = 1.0f
	};
	VkRect2D scissor // area within viewport to actually write pixels within
	{
		.offset = {0, 0},
		.extent = extent,
	};

	vkCmdSetViewport(cmd, 0, 1, &viewport);
	vkCmdSetScissor(cmd, 0, 1, &scissor);

	// bind graphics pipeline and draw batches
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_graphicsPipeline);
	vkCmdPushConstants(cmd, m_graphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		0, sizeof(PushConstants), &pc);
	drawIndirect(cmd, m_graphicsPipelineLayout, pc, frame.cameraDraws, frame.cameraVisible);

	// sky pass
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_skyPipeline);
	vkCmdDraw(cmd, 3, 1, 0, 0);

	// end rendering commands
	vkCmdEndRendering(cmd);

	// transition image from color attachment optimal to present optimal
	m_device->transitionImageLayout(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_ASPECT_COLOR_BIT);
}

void Renderer::drawIndirect(VkCommandBuffer cmd, VkPipelineLayout layout, PushConstants pc,
	const Buffer& draws, const Buffer& visible)
{
	pc.visible = bufferAddress(m_device->vk(), visible.vk());
	vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	vkCmdBindIndexBuffer(cmd, m_assets->GetIndexBuffer().vk(), 0, VK_INDEX_TYPE_UINT32);
	vkCmdDrawIndexedIndirect(cmd, draws.vk(), 0, m_drawCount, sizeof(VkDrawIndexedIndirectCommand));
}

void Renderer::shadowPass(VkCommandBuffer cmd, PushConstants pc)
{
	// wait for fragment shader to sample shadow map then transition to depth attachment
	VkImageMemoryBarrier2 toDepth
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
		.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
		.srcAccessMask = VK_ACCESS_2_NONE,
		.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
		.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		.image = m_shadowMap.vk(),
		.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 },
	};
	VkDependencyInfo dep
	{ 
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, 
		.imageMemoryBarrierCount = 1, 
		.pImageMemoryBarriers = &toDepth 
	};
	vkCmdPipelineBarrier2(cmd, &dep);

	VkRenderingAttachmentInfo depth
	{
		.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
		.imageView = m_shadowMap.view(),
		.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
		.storeOp = VK_ATTACHMENT_STORE_OP_STORE, // contents need to be visible by fragment shader
		.clearValue = {.depthStencil = { 1.0f, 0 } },
	};
	VkRenderingInfo info
	{
		.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
		.renderArea = { { 0, 0 }, { kShadowMapSize, kShadowMapSize } },
		.layerCount = 1,
		.pDepthAttachment = &depth,
	};
	vkCmdBeginRendering(cmd, &info);

	// set dynamic state
	VkViewport viewport{ 0.0f, 0.0f, float(kShadowMapSize), float(kShadowMapSize), 0.0f, 1.0f };
	VkRect2D scissor{ { 0, 0 }, { kShadowMapSize, kShadowMapSize } };
	vkCmdSetViewport(cmd, 0, 1, &viewport);
	vkCmdSetScissor(cmd, 0, 1, &scissor);

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_shadowPipeline);
	Frame& frame = m_frames[m_currentFrame];
	drawIndirect(cmd, m_graphicsPipelineLayout, pc, frame.shadowDraws, frame.shadowVisible);

	vkCmdEndRendering(cmd);

	// depth writes done make depth attachment visible to shader
	VkImageMemoryBarrier2 toRead = toDepth;
	toRead.srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
	toRead.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	toRead.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	toRead.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
	toRead.oldLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	dep.pImageMemoryBarriers = &toRead;
	vkCmdPipelineBarrier2(cmd, &dep);
}

void Renderer::updateLocalScatter(VkCommandBuffer cmd)
{
	if (m_localScatter.empty()) return;
	using namespace terrain;
	const VkDevice device = m_device->vk();

	// the previous frame's cull + vertex shaders may still be reading these slots
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_placementPipeline);

	PlacementPushConstants pc
	{
		.heights = bufferAddress(device, m_heightfield.vk()),
		.assets = bufferAddress(device, m_localAssetBuffer.vk()),
		.counts = 0, // unused locally
		.instances = bufferAddress(device, m_assets->GetInstanceBuffer().vk()),
		.terrainOrigin = { -kSize * 0.5f, -kSize * 0.5f },
		.triangleSize = kTriangleSize,
		.verticesPerSide = kVerticesPerSide,
		.maxHeight = kAmplitude,
		.localMode = 1,
	};
	const glm::vec2 cam(m_uniforms.cameraPos.x, m_uniforms.cameraPos.z);
	pc.cameraLocal = cam - pc.terrainOrigin;

	for (uint32_t a = 0; a < m_localScatter.size(); ++a)
	{
		const uint32_t grid = m_localGrid[a];
		const glm::ivec2 camCell = glm::ivec2(glm::floor((cam - pc.terrainOrigin) / m_localScatter[a].spacing));

		pc.asset = a;
		pc.gridSize = grid;
		pc.cellOrigin = camCell - glm::ivec2(int(grid / 2)); // window centred on the camera

		vkCmdPushConstants(cmd, m_computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
		vkCmdDispatch(cmd, (grid + 7) / 8, (grid + 7) / 8, 1); // local_size 8x8
	}

	// new instances visible to the cull pass and the vertex shaders
	memoryBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
}

void Renderer::beginCommandBuffer(VkCommandBuffer& cmd)
{
	VkCommandBufferBeginInfo beginInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT // indicates that command buffer will be submitted once then reset in between submissions
	};
	vkBeginCommandBuffer(cmd, &beginInfo);
}

/*
* Utility shader loading function (creates vkShaderModule from glsl file)
*/
VkShaderModule Renderer::createShaderModule(const std::string& prefix)
{
	// load shader from shader path
	/*
	* 	std::filesystem::path shaderPath =
		std::filesystem::path("src") / "shaders" / (prefix + ".spv");
	*/

	// open file (start reading) 
	std::ifstream file(prefix, std::ios::ate | std::ios::binary); // TODO: fix from hardcoded absolute path
	if (!file.is_open())
	{
		throw std::runtime_error("Failed to open shader file");
	}

	// get file size information and populate buffer
	size_t fileSize = static_cast<size_t>(file.tellg());
	std::vector<char> buffer(fileSize);
	file.seekg(0); // return to beggining of file for reading
	file.read(buffer.data(), fileSize);

	// create shader module
	VkShaderModuleCreateInfo moduleCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = fileSize,
		.pCode = reinterpret_cast<const uint32_t*>(buffer.data())
	};

	VkShaderModule module;
	VK_CHECK(vkCreateShaderModule(m_device->vk(), &moduleCreateInfo, nullptr, &module),
		"Failed to create shader module");
	return module;
}