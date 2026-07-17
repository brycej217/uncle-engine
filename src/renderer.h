#pragma once

#include "instance.h"
#include "device.h"
#include "swapchain.h"

#include "vulkan/vulkan.h"

struct GLFWwindow;

struct Frame
{
	VkCommandPool commandPool; // memory allocated for command buffers to be created
	VkCommandBuffer commandBuffer;
	VkFence fence; // signaled when commands have finished executing
	VkSemaphore imageAcquiredSemaphore; // signaled when image has been successfully acquired from swapchain
};

/*
* Class which encapsulates rendering functionality via Vulkan
*/
class Renderer
{
public:
	void Init(GLFWwindow* window, const Instance* instance, const Device* device);
	void Render(const DrawGlobals& drawGlobals, const std::vector<DrawItem>& drawItems); // render loop function (synchronization draw calls)
	void Update(float deltaTime);
	void CreateDescriptorSets(const DrawGlobals& drawGlobals);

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

	VkDescriptorSet m_bindlessSet;
	VkPipelineLayout m_geometryPipelineLayout;

	VkPipeline m_geometryPipeline;

	// per frame rendering objects
	std::vector<Frame> m_frames;
	std::vector<VkSemaphore> m_renderFinishedSemaphores;
	
	uint32_t kFrames = 2;
	uint32_t m_currentFrame = 0;
	float m_time = 0;

	Image m_depthImage;
	Buffer m_uniformBuffer;
	VkSampler m_sampler; // TODO: create various samplers

	void createPipelineLayout();
	void createPipeline();
	void createRenderingObjects();
	void createSynchronizationObjects();
	void execute(VkCommandBuffer& cmd, uint32_t imageIndex, const DrawGlobals& drawGlobals, const std::vector<DrawItem>& drawItems); // draw call command recording

	// command buffer recording methods
	void beginCommandBuffer(VkCommandBuffer& cmd);

	// update methods
	void updateUniforms(float deltaTime);

	// utility methods
	VkShaderModule createShaderModule(const std::string& prefix);

	// debug values
	std::vector<Vertex> m_vertices = {
		// Triangle 1: bottom-left, bottom-right, top-right
		{ { -1.0f, -1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } },   // bottom-left,  red
		{ {  1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } },   // bottom-right, green
		{ {  1.0f,  1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },   // top-right,    blue

		// Triangle 2: bottom-left, top-right, top-left
		{ { -1.0f, -1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } },   // bottom-left,  red
		{ {  1.0f,  1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } },   // top-right,    blue
		{ { -1.0f,  1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } },   // top-left,     yellow
	};
};