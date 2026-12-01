#pragma once

#include "instance.h"
#include "device.h"
#include "swapchain.h"
#include "camera.h"
#include "resources.h"
#include "assets.h"

#include "vulkan/vulkan.h"

struct GLFWwindow;

struct Frame
{
	VkCommandPool commandPool; // memory allocated for command buffers to be created
	VkCommandBuffer commandBuffer;
	VkFence fence; // signaled when commands have finished executing
	VkSemaphore imageAcquiredSemaphore; // signaled when image has been successfully acquired from swapchain
	Buffer uniformBuffer;
	VkDescriptorSet descriptorSet;
	Buffer cameraDraws;
	Buffer shadowDraws;
	Buffer cameraVisible;
	Buffer shadowVisible;
};

struct PushConstants
{
	VkDeviceAddress meshes;
	VkDeviceAddress materials;
	VkDeviceAddress instances;
	VkDeviceAddress frame;
	VkDeviceAddress visible;
	VkDeviceAddress terrain;
};
static_assert(sizeof(PushConstants) == 48);

struct CullPushConstants
{
	VkDeviceAddress meshes;
	VkDeviceAddress instances;
	VkDeviceAddress draws;
	VkDeviceAddress visible;
	glm::vec4 planes[6];
	glm::vec3 cameraPos; 
	float maxDistance;
	uint32_t instanceCount;
	uint32_t planeMask;
	glm::vec3 lodDistances;
	uint32_t lodBias;
};
static_assert(sizeof(CullPushConstants) == 168);

struct ScatterPoint
{
	glm::vec3 point;
	uint32_t asset;
};

struct DensityPushConstants
{
	VkDeviceAddress assets;
	uint32_t asset;
	uint32_t mapSize;
	float triangleSize;
	float maxHeight;
	float noiseScale;
	float noiseAmount; // Perlin noise vs band
};

struct PointPushConstants
{
	VkDeviceAddress assets;
	VkDeviceAddress points;
	VkDeviceAddress counter;
	glm::vec2 terrainOrigin;
	float triangleSize;
	uint32_t mapSize;
	uint32_t asset;
	uint32_t gridSize;
	uint32_t capacity;
	uint32_t _pad;
};
static_assert(sizeof(PointPushConstants) == 56);

static constexpr glm::vec3 kLodDistances{ 60.0f, 200.0f, 600.0f };

enum Binding
{
	TEXTURES,
	SHADOW_MAP
};

/*
* Class which encapsulates rendering functionality via Vulkan
*/
class Renderer
{
public:
	void Init(GLFWwindow* window, const Instance* instance, const Device* device, Assets* assets);
	void Render(); // render loop function (synchronization draw calls)
	void Update(Camera* camera, float deltaTime);
	void CreateDescriptorSets(const std::vector<GPUTexture>& textures);
	void CreateDrawBuffers(const std::vector<GPUInstance>& instances);
	void SetEnvironment(uint32_t texture, float maxLod);
	std::vector<GPUInstance> SetLocalScatter(std::vector<ScatterAsset> assets, float radius, uint32_t firstSlot);
	std::vector<GPUInstance> PlaceAssets(std::vector<ScatterAsset> scatter);

private:
	// borrowed handles
	GLFWwindow* m_window;
	const Instance* m_instance = nullptr;
	const Device* m_device = nullptr;
	Assets* m_assets = nullptr;

	Swapchain m_swapchain;

	// vulkan objects
	const uint32_t kMaxResources = 16384; // clamp to device limit
	VkDescriptorPool m_descriptorPool;
	VkDescriptorSetLayout m_bindlessSetLayout;
	VkPipelineLayout m_graphicsPipelineLayout;
	VkPipeline m_graphicsPipeline;
	VkPipeline m_skyPipeline;
	VkPipeline m_shadowPipeline;

	// terrain
	Image m_terrainMap;
	VkDescriptorSetLayout m_terrainBuildSetLayout;
	VkPipelineLayout m_terrainBuildPipelineLayout;
	VkPipeline m_terrainBuildPipeline;
	VkDescriptorPool m_terrainBuildPool;
	VkDescriptorSet m_terrainBuildSet;
	void createTerrainBuildPipeline();

public: 
	void GenerateTerrain(Handle<GPUMesh> terrainMesh);
	
private:

	// scatter
	static constexpr uint32_t kMaxScatterPoints = 1u << 21;
	std::vector<ScatterAsset> m_scatterAssets;
	std::vector<Image> m_densityMaps;
	uint32_t kScatterAssetCount;
	Buffer m_scatterAssetBuffer;
	Buffer m_scatterPoints;
	Buffer m_scatterPointCount;
	uint32_t m_scatterPointTotal = 0;

	VkDescriptorSetLayout m_scatterSetLayout;
	VkPipelineLayout m_scatterPipelineLayout;
	VkDescriptorPool m_scatterPool;
	VkDescriptorSet m_scatterSet = VK_NULL_HANDLE;
	VkPipeline m_densityPipeline;
	VkPipeline m_pointsPipeline;
	void createPlacementPipeline();

public:
	void GenerateScatterPoints();

private:
	// compute
	VkPipelineLayout m_computePipelineLayout;
	VkPipeline m_heightfieldPipeline;
	VkPipeline m_hydraulicPipeline;
	VkPipeline m_placementPipeline;

	// cull
	VkPipelineLayout m_cullPipelineLayout;
	VkPipeline m_cullPipeline;

	// per frame rendering objects
	std::vector<Frame> m_frames;
	std::vector<VkSemaphore> m_renderFinishedSemaphores;
	
	static constexpr uint32_t kFrames = 2;
	FrameUniforms m_uniforms;
	uint32_t m_currentFrame = 0;
	float m_time = 0;

	Image m_depthImage;
	VkSampler m_sampler; // TODO: create various samplers

	// params
	static constexpr float kDrawDistance = 10000.0f;

	// culling
	Buffer m_drawTemplate; // copied into draw buffers each frame
	uint32_t m_meshCount = 0;
	uint32_t m_instanceCount = 0;
	uint32_t m_drawCount = 0;
	
	// shadow mapping
	static constexpr uint32_t kShadowMapSize = 4096;
	static constexpr float kShadowDepth = 4000.0f;
	static constexpr float kShadowDistance = 1000.0f;  // shadows stop this far from the camera
	float m_shadowRadius = 0.0f;

	Image m_shadowMap;
	VkSampler m_shadowSampler;
	glm::mat4 m_lightView;
	glm::vec2 m_shadowCenter; // light-space xy of box center

	Buffer m_heightfield;

	// local scatter
	std::vector<ScatterAsset> m_localScatter;
	std::vector<uint32_t> m_localGrid; // cells per side, per asset
	Buffer m_localAssetBuffer;

	void createPipelineLayout();
	void createGraphicsPipeline();
	void createSkyPipeline();
	void createShadowPipeline();
	
	// compute pipeline
	void createComputePipelines();
	void createComputePipeline(std::string filePath, VkPipeline& pipeline, VkPipelineLayout layout);
	void createRenderingObjects();
	void createSynchronizationObjects();
	void cull(VkCommandBuffer cmd);
	void execute(VkCommandBuffer& cmd, uint32_t imageIndex); // draw call command recording
	void drawIndirect(VkCommandBuffer cmd, VkPipelineLayout layout, PushConstants pc,
		const Buffer& draws, const Buffer& visible);
	void shadowPass(VkCommandBuffer cmd, PushConstants pc);

	void updateLocalScatter(VkCommandBuffer cmd);

	// command buffer recording methods
	void beginCommandBuffer(VkCommandBuffer& cmd);

	// utility methods
	VkShaderModule createShaderModule(const std::string& prefix);
};