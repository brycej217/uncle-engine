#include "renderer.h"

#include "utils.h"

void Renderer::Init(GLFWwindow* const window)
{
	m_instance.Init(window);
	m_device.Init(m_instance);
	m_swapchain.Init(window, m_instance, m_device);
	createPipelineLayout();
	//createPipeline();
	createRenderingResources();
	createDescriptorSets();
}

/*
* Specifies interface of resources that graphics pipeline can expect to recieve during execution
*/
void Renderer::createPipelineLayout()
{
	// create descriptor pool (allocates chunk of GPU memory which can then be suballocated to descriptor sets)
	// TODO: upgrade from singular uniform buffer
	std::array<VkDescriptorPoolSize, 1> descriptorPoolSizes
	{ {
		{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1} // specifies across entire pool there will be space for N descriptors
	} };

	VkDescriptorPoolCreateInfo descriptorPoolCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = 1, // specifies that across all C sets there can be N descriptors
		.poolSizeCount = static_cast<uint32_t>(descriptorPoolSizes.size()),
		.pPoolSizes = descriptorPoolSizes.data()
	};

	VK_CHECK(vkCreateDescriptorPool(m_device.vk(), &descriptorPoolCreateInfo, nullptr, &m_descriptorPool), 
		"Failed to create descriptor pool");

	// create descriptor set layout (describes shape of descriptor set (type of bindings, num descriptors at each binding, stage flags))
	std::array<VkDescriptorSetLayoutBinding, 1> descriptorSetLayoutBindings
	{ {
		{.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, // binding (slot) 0 of descriptor set will be 1 uniform buffer descriptor
		.descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_VERTEX_BIT}
	} };
	
	VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = static_cast<uint32_t>(descriptorSetLayoutBindings.size()),
		.pBindings = descriptorSetLayoutBindings.data()
	};

	VK_CHECK(vkCreateDescriptorSetLayout(m_device.vk(), &descriptorSetLayoutCreateInfo, nullptr, &m_descriptorSetLayout), 
		"Failed to create descriptor set layout");

	// PIPELINE LAYOUT
	// describes what descriptor sets (tables of descriptors + push constants) the pipeline can expect
	VkPushConstantRange pushConstantRange // represents data that will be placed directly into registers for shader access (?)
	{
		.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		.offset = 0,
		.size = 64
	};

	VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1,
		.pSetLayouts = &m_descriptorSetLayout,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushConstantRange
	};

	VK_CHECK(vkCreatePipelineLayout(m_device.vk(), &pipelineLayoutCreateInfo, nullptr, &m_geometryPipelineLayout), 
		"Failed to create geometry pipeline layout");
}

/*
* Creates pipeline object that GPU will execute when encountering the vkCmdDraw series
*/
void Renderer::createPipeline()
{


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
		.depthCompareOp = VK_COMPARE_OP_LESS, // lower depth values will be written to depth image
		.depthBoundsTestEnable = VK_FALSE,
		.stencilTestEnable = VK_FALSE
	};

	// MULTISAMPLE STATE
	// determines antialiasing settings
	VkPipelineMultisampleStateCreateInfo multisampleState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT, // no MSAA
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

	// VERTEX INPUT STATE

	// set up vertex input state (TODO: replace with vertex storage buffer)
	VkVertexInputBindingDescription vertexBinding
	{
		.binding = 0, // binding number that structure describes
		.stride = sizeof(Vertex),
		.inputRate = VK_VERTEX_INPUT_RATE_VERTEX // signals that vertex attribute addressing is a function of vertex index
	};

	auto& vertexAttributes = Vertex::getAttributes();
	VkPipelineVertexInputStateCreateInfo vertexInputState
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = 1, // we are only binding one (type) of vertex buffer for now
		.pVertexBindingDescriptions = &vertexBinding,
		.vertexAttributeDescriptionCount = static_cast<uint32_t>(vertexAttributes.size()),
		.pVertexAttributeDescriptions = vertexAttributes.data()
	};

	// can just specify rendering attachment format during pipeline creation rather than renderpasses with dynamic rendering
	VkPipelineRenderingCreateInfo renderingAttachmentInfo
	{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.colorAttachmentCount = 1,
		.pColorAttachmentFormats = &m_swapchain.getInfo().surfaceFormat.format,
		.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT, // TODO: query swapchain
	};

	VkGraphicsPipelineCreateInfo pipelineInfo
	{
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.pNext = &renderingAttachmentInfo, // dynamic rendering
		.stageCount = 2, // vertex and fragment for now
		.pStages = nullptr, // TODO: create stages (modules, etc)
		.pVertexInputState = &vertexInputState,
		.pInputAssemblyState = &inputAssemblyState,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizationState,
		.pMultisampleState = &multisampleState,
		.pDepthStencilState = &depthStencilState,
		.pColorBlendState = &colorBlendState,
		.pDynamicState = &dynamicState, // set dynamic viewport and scissor settings
		.layout = m_geometryPipelineLayout,
		.renderPass = VK_NULL_HANDLE, // must be set to null for dynamic rendering
		.subpass = 0
	};

	VK_CHECK(vkCreateGraphicsPipelines(m_device.vk(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_geometryPipeline),
		"Failed to create graphics pipeline");
}

void Renderer::createRenderingResources()
{
	BufferDesc uniformBufferDesc
	{
		.size = sizeof(DrawUniforms),
		.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
		.allocFlags = 0
	};

	BufferDesc vertexBufferDesc
	{
		.size = sizeof(Vertex) * m_vertices.size(),
		.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
		.allocFlags = 0
	};

	m_uniformBuffer = m_device.createBuffer(uniformBufferDesc, &m_uniforms);
	m_vertexBuffer = m_device.createBuffer(vertexBufferDesc, m_vertices.data());
}

void Renderer::createDescriptorSets()
{
	// allocate descriptor set from pool (contents are still uninitialized)
	VkDescriptorSetAllocateInfo descriptorSetAllocateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = m_descriptorPool,
		.descriptorSetCount = 1, // allocate 1 descriptor set from the pool of (layout) type
		.pSetLayouts = &m_descriptorSetLayout
	};

	VK_CHECK(vkAllocateDescriptorSets(m_device.vk(), &descriptorSetAllocateInfo, &m_descriptorSet), 
		"Failed to allocate descriptor set");

	// write (update) descriptor set with actual resource information
	VkDescriptorBufferInfo bufferInfo
	{
		.buffer = m_uniformBuffer.vk(),
		.offset = 0,
		.range = sizeof(DrawUniforms) // size in bytes used for descriptor update
	};

	VkWriteDescriptorSet write
	{
		.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		.dstSet = m_descriptorSet,
		.dstBinding = 0, // write binding 0 (slot of uniform buffer)
		.dstArrayElement = 0, // only contains one uniform buffer
		.descriptorCount = 1,
		.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
		.pBufferInfo = &bufferInfo
	};
	vkUpdateDescriptorSets(m_device.vk(), 1, &write, 0, nullptr);
}
