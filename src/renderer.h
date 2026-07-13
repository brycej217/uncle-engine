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
	void Init(GLFWwindow* const window);
	void Render(); // render loop function (synchronization draw calls)

private:
	// TODO: replace with singleton
	GLFWwindow* m_window;

	// custom wrapper objects
	Instance m_instance;
	Device m_device;
	Swapchain m_swapchain;

	// vulkan objects
	VkDescriptorPool m_descriptorPool;
	VkDescriptorSetLayout m_descriptorSetLayout;
	VkDescriptorSet m_descriptorSet;
	VkPipelineLayout m_geometryPipelineLayout;

	VkPipeline m_geometryPipeline;

	// per frame rendering objects
	std::vector<Frame> m_frames;
	std::vector<VkSemaphore> m_renderFinishedSemaphores;
	uint32_t kFrames = 2;
	uint32_t m_currentFrame = 0;

	Buffer m_uniformBuffer;
	Buffer m_vertexBuffer;

	void createPipelineLayout();
	void createPipeline();
	void createRenderingResources();
	void createDescriptorSets();
	void execute(VkCommandBuffer& cmd, uint32_t imageIndex); // draw call command recording

	// command buffer recording methods
	void beginCommandBuffer(VkCommandBuffer& cmd);

	// utility methods
	VkShaderModule createShaderModule(const std::string& prefix);

	// debug values
	std::vector<Vertex> m_vertices = 
	{
		{ { -0.5f,  0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
		{ {  0.5f,  0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
		{ {  0.0f, -0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f } },
	};

	DrawUniforms m_uniforms = 
	{
		.invView = glm::mat4(1.0f),
		.invProj = glm::mat4(1.0f),
	};
};