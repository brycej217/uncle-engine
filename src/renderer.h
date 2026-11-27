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
	Buffer instanceBuffer;
	Buffer shadowInstanceBuffer;
};

struct PushConstants
{
	VkDeviceAddress meshes;
	VkDeviceAddress materials;
	VkDeviceAddress instances;
	VkDeviceAddress frame;
};
static_assert(sizeof(PushConstants) == 32);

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
	void Render(const std::vector<GPUInstance>& instances); // render loop function (synchronization draw calls)
	void Update(Camera* camera, float deltaTime);
	void CreateDescriptorSets(const std::vector<GPUTexture>& textures);
	void CreateInstanceBuffers(uint32_t maxInstances);
	void GenerateTerrain(Handle<GPUMesh> terrainMesh);
	void SetEnvironment(uint32_t texture, float maxLod);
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
	
	// compute
	VkPipelineLayout m_computePipelineLayout;
	VkPipeline m_heightfieldPipeline;
	VkPipeline m_terrainBuildPipeline;
	VkPipeline m_hydraulicPipeline;
	VkPipeline m_placementPipeline;

	// per frame rendering objects
	std::vector<Frame> m_frames;
	std::vector<VkSemaphore> m_renderFinishedSemaphores;
	std::vector<GPUInstance> m_visible;
	
	static constexpr uint32_t kFrames = 2;
	FrameUniforms m_uniforms;
	uint32_t m_currentFrame = 0;
	float m_time = 0;

	Image m_depthImage;
	VkSampler m_sampler; // TODO: create various samplers

	// params
	static constexpr float kDrawDistance = 5000.0f;

	// shadow mapping
	static constexpr uint32_t kShadowMapSize = 4096;
	static constexpr float kShadowRadius = 1000.0f; // half-width of the shadowed square around the camera
	static constexpr float kShadowDepth = 4000.0f;
	static constexpr float kShadowDistance = 1000.0f;  // shadows stop this far from the camera
	float m_shadowRadius = 0.0f;

	Image m_shadowMap;
	VkSampler m_shadowSampler;
	glm::mat4 m_lightView;
	glm::vec2 m_shadowCenter; // light-space xy of box center
	std::vector<GPUInstance> m_shadowCasters;

	Buffer m_heightfield;

	void createPipelineLayout();
	void createGraphicsPipeline();
	void createSkyPipeline();
	void createShadowPipeline();
	
	// compute pipeline
	void createComputePipelines();
	void createComputePipeline(std::string filePath, VkPipeline& pipeline);
	void createRenderingObjects();
	void createSynchronizationObjects();
	void Cull(const std::vector<GPUInstance>& instances);
	void execute(VkCommandBuffer& cmd, uint32_t imageIndex, const std::vector<GPUInstance>& instances); // draw call command recording
	void drawBatches(VkCommandBuffer cmd, const std::vector<GPUInstance>& instances);
	void shadowPass(VkCommandBuffer cmd, PushConstants pc);

	// command buffer recording methods
	void beginCommandBuffer(VkCommandBuffer& cmd);

	// utility methods
	VkShaderModule createShaderModule(const std::string& prefix);
};