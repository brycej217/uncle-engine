#pragma once

#include "instance.h"
#include "device.h"
#include "swapchain.h"
#include "camera.h"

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
};

enum Binding
{
	VERTEX_BUFFER,
	TEXTURES,
	CAMERA_BUFFER,
	TRANSFORM_BUFFER,
	LIGHT_BUFFER
};

/*
* Class which encapsulates rendering functionality via Vulkan
*/
class Renderer
{
public:
	void Init(GLFWwindow* window, const Instance* instance, const Device* device);
	void Render(const DrawGlobals& drawGlobals, const std::vector<DrawItem>& drawItems); // render loop function (synchronization draw calls)
	void Update(Camera* camera, float deltaTime);
	void CreateDescriptorSets(const DrawGlobals& drawGlobals);
	void GenerateTerrain(const DrawGlobals& drawGlobals, const DrawItem& terrainItem);

private:
	// borrowed handles
	GLFWwindow* m_window;
	const Instance* m_instance = nullptr;
	const Device* m_device = nullptr;

	Swapchain m_swapchain;

	// vulkan objects
	const uint32_t kMaxResources = 16384; // clamp to device limit
	VkDescriptorPool m_descriptorPool;
	VkDescriptorSetLayout m_bindlessSetLayout;
	VkPipelineLayout m_geometryPipelineLayout;
	VkPipeline m_geometryPipeline;
	
	// compute
	VkPipelineLayout m_computePipelineLayout;
	VkPipeline m_heightfieldPipeline;
	VkPipeline m_terrainBuildPipeline;
	VkPipeline m_hydraulicPipeline;

	// per frame rendering objects
	std::vector<Frame> m_frames;
	std::vector<VkSemaphore> m_renderFinishedSemaphores;
	
	static constexpr uint32_t kFrames = 2;
	DrawUniforms m_uniforms;
	uint32_t m_currentFrame = 0;
	float m_time = 0;

	Image m_depthImage;
	VkSampler m_sampler; // TODO: create various samplers

	Buffer m_heightfield;

	void createPipelineLayout();
	void createGraphicsPipeline();
	void createComputePipelines();
	void createComputePipeline(std::string filePath, VkPipeline& pipeline);
	void createRenderingObjects();
	void createSynchronizationObjects();
	void execute(VkCommandBuffer& cmd, uint32_t imageIndex, const DrawGlobals& drawGlobals, const std::vector<DrawItem>& drawItems); // draw call command recording

	// command buffer recording methods
	void beginCommandBuffer(VkCommandBuffer& cmd);

	// utility methods
	VkShaderModule createShaderModule(const std::string& prefix);
};