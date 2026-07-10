#pragma once

#include "instance.h"
#include "device.h"
#include "swapchain.h"

#include "vulkan/vulkan.h"

struct GLFWwindow;

/*
* Class which encapsulates rendering functionality via Vulkan
*/
class Renderer
{
public:
	void Init(GLFWwindow* const window);

private:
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

	Buffer m_uniformBuffer;
	Buffer m_vertexBuffer;

	void createPipelineLayout();
	void createPipeline();
	void createRenderingResources();
	void createDescriptorSets();

	// debug debug debug
	std::vector<Vertex> m_vertices
	{

	};

	DrawUniforms m_uniforms
	{

	};
};