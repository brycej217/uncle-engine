#include <iostream>
#include <vector>
#include <set>

#include "device.h"
#include "instance.h"
#include "utils.h"

void Device::Init(const Instance* instance)
{
	m_instance = instance;

	selectPhysicalDevice();
	createLogicalDevice();
	createAllocator();
	createTransferCommandPool();
	createUploadCommandPool();
}

/*
* Query and select best physical device on machine which implements Vulkan and supports required features/extensions.
*/
void Device::selectPhysicalDevice()
{
	// enumerate physical devices exposed by ICD's
	VkInstance vulkanInstance = m_instance->vk();
	uint32_t physicalDeviceCount = 0;
	vkEnumeratePhysicalDevices(vulkanInstance, &physicalDeviceCount, nullptr);
	std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
	vkEnumeratePhysicalDevices(vulkanInstance, &physicalDeviceCount, physicalDevices.data());

	// query physical device properties, features, extensions, queue families, and determine best gpu
	for (auto& gpu : physicalDevices)
	{
		// query physical device properties (supported API version, device type, limits, etc.)
		VkPhysicalDeviceProperties2 physicalDeviceProperties2{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; // TODO: query chain
		vkGetPhysicalDeviceProperties2(gpu, &physicalDeviceProperties2);

		// query available features (toggleable functionality the gpu can optionally do that might change driver code paths)
		VkPhysicalDeviceVulkan13Features features13
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
			.pNext = nullptr // TODO: keep chaining up
		};
		VkPhysicalDeviceVulkan12Features features12
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
			.pNext = &features13,
		};
		VkPhysicalDeviceFeatures2 physicalDeviceFeatures2
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
			.pNext = &features12
		};
		vkGetPhysicalDeviceFeatures2(gpu, &physicalDeviceFeatures2);

		// enumerate and query available extensions (addendums to the API that may enable functions, structs, enums, and features, etc.)
		uint32_t deviceExtensionCount = 0;
		vkEnumerateDeviceExtensionProperties(gpu, nullptr, &deviceExtensionCount, nullptr);
		std::vector<VkExtensionProperties> deviceExtensions(deviceExtensionCount);
		vkEnumerateDeviceExtensionProperties(gpu, nullptr, &deviceExtensionCount, deviceExtensions.data());

		//	query available queue families and details (separate command processors on the physical hardware that might support reading and dispatching from multiple "queues" at once)
		uint32_t queueFamilyCount = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(gpu, &queueFamilyCount, nullptr);
		std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
		vkGetPhysicalDeviceQueueFamilyProperties(gpu, &queueFamilyCount, queueFamilies.data());

		QueueFamilyIndices queueFamilyIndices{};
		for (int i = 0; i < queueFamilyCount; ++i)
		{
			const auto flags = queueFamilies[i].queueFlags; // setup logically checkable flags to determine queue type properties
			const bool hasGraphics = flags & VK_QUEUE_GRAPHICS_BIT;
			const bool hasCompute = flags & VK_QUEUE_COMPUTE_BIT;
			const bool hasTransfer = flags & VK_QUEUE_TRANSFER_BIT;

			if (hasGraphics) // graphics family found
			{
				// determine if graphics queue also has present support (almost always the case)
				VkBool32 supportsPresent = VK_FALSE;
				//vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, ) TODO: create surface
				queueFamilyIndices.graphics = i;
			}

			if (hasCompute && !hasGraphics) // check for standalone compute queue family (graphics queues implicitly support compute)
			{
				queueFamilyIndices.compute = i;
			}

			if (hasTransfer && !hasGraphics && !hasCompute) // check for standalone transfer queue family (graphics and compute queues implicitly support transfer)
			{
				queueFamilyIndices.transfer = i;
			}
		}

		// query and store physical device memory properties
		VkPhysicalDeviceMemoryProperties memoryProperties{};
		vkGetPhysicalDeviceMemoryProperties(gpu, &memoryProperties); // TODO: actually factor in memory properties to decision making

		// query physical device format properties
		VkFormatProperties formatProperties{};
		vkGetPhysicalDeviceFormatProperties(gpu, VK_FORMAT_R8G8B8A8_UNORM, &formatProperties); // TODO: actually factor in format properties to decision making

		// best GPU has been selected stop searching
		if (queueFamilyIndices.graphics.has_value()) // TODO: more robust check
		{
			m_gpu = gpu;
			std::cout << "Selected physical device: " << physicalDeviceProperties2.properties.deviceName << std::endl;

			// store gpu information
			m_physicalDeviceInfo =
			{
				.properties = physicalDeviceProperties2,
				.features = physicalDeviceFeatures2,
				.features12 = features12,
				.features13 = features13,
				.supportedExtensions = std::move(deviceExtensions),
				.queueFamilyIndices = queueFamilyIndices,
				.memoryProperties = memoryProperties,
				.formatProperties = formatProperties
			};

			GetSurfaceInfo(); // use surface info method to query surface capabilities

			return;
		}
	}
}

/*
* Create logical device which encapsulates Vulkan application's session with physical hardware on machine.
*/
void Device::createLogicalDevice()
{
	// request queues from queue families
	QueueFamilyIndices& familyIndices = m_physicalDeviceInfo.queueFamilyIndices;
	std::set<uint32_t> uniqueFamilyIndices = { familyIndices.graphics.value() }; // create set of integers representing all unique queue families (with graphics required)
	// compute and transfer can be added optionally
	if (familyIndices.compute.has_value())
	{
		uniqueFamilyIndices.insert(familyIndices.compute.value());
	}
	if (familyIndices.transfer.has_value())
	{
		uniqueFamilyIndices.insert(familyIndices.transfer.value());
	}

	std::vector<VkDeviceQueueCreateInfo> queueCreateInfos{};
	float priority = 1.0f; // Vulkan spec states that drivers are free to ignore queue priority (utilize synchronization primitives instead)
	for (uint32_t index : uniqueFamilyIndices)
	{
		queueCreateInfos.push_back(
			{
				.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
				.queueFamilyIndex = index,
				.queueCount = 1, // for most applications we only need one queue
				.pQueuePriorities = &priority // only one queue so no need for an array of queue priorities
			}
		);
	}

	// TODO: better checking
	// enable requested features if they are supported
	VkPhysicalDeviceVulkan13Features enabled13
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
		.pNext = nullptr,
		.synchronization2 = VK_TRUE,
		.dynamicRendering = VK_TRUE, // TODO: actually use queries
	};
	VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomicFloatFeatures
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT,
		.pNext = &enabled13,
		.shaderBufferFloat32AtomicAdd = VK_TRUE,
	};
	VkPhysicalDeviceVulkan12Features enabled12
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
		.pNext = &atomicFloatFeatures,
		.descriptorIndexing = VK_TRUE, // TODO: actually use queries (enables descriptor indexing, update after bind, and nonuniform indexing)
		.shaderUniformBufferArrayNonUniformIndexing = VK_TRUE, 
		.shaderSampledImageArrayNonUniformIndexing = VK_TRUE,
		.shaderStorageBufferArrayNonUniformIndexing = VK_TRUE,
		.descriptorBindingUniformBufferUpdateAfterBind = VK_TRUE,
		.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
		.descriptorBindingStorageBufferUpdateAfterBind = VK_TRUE,
		.descriptorBindingPartiallyBound = VK_TRUE,
		.runtimeDescriptorArray = VK_TRUE,
		.scalarBlockLayout = VK_TRUE, // allows us to ignore padding (TODO: learn about padding)
		.bufferDeviceAddress = VK_TRUE,

	};
	VkPhysicalDeviceFeatures2 enabledFeatures2
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
		.pNext = &enabled12,
		.features = 
		{
			.multiDrawIndirect = VK_TRUE,
			.drawIndirectFirstInstance = VK_TRUE,
			.samplerAnisotropy = VK_TRUE, // sharpens textures viewed at steep angles
			.shaderStorageImageExtendedFormats = VK_TRUE,
		}
	};

	// enable requested extensions if they are supported
	std::vector<const char*> enabledDeviceExtensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME }; // required for swapchain functionality

	// create logical device
	VkDeviceCreateInfo deviceCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
		.pNext = &enabledFeatures2,
		.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size()),
		.pQueueCreateInfos = queueCreateInfos.data(),
		.enabledLayerCount = 0, // deprecated, ignore
		.ppEnabledLayerNames = nullptr, // deprecated, ignore
		.enabledExtensionCount = static_cast<uint32_t>(enabledDeviceExtensions.size()),
		.ppEnabledExtensionNames = enabledDeviceExtensions.data(),
		.pEnabledFeatures = nullptr // must be null when using features2
	};

	VK_CHECK(vkCreateDevice(m_gpu, &deviceCreateInfo, nullptr, &m_device), "Failed to create logical device\n");

	// retrieve queue handles from logical device
	vkGetDeviceQueue(m_device, familyIndices.graphics.value(), 0, &m_graphicsQueue); // graphics queue is required
	if (familyIndices.compute.has_value())
	{
		vkGetDeviceQueue(m_device, familyIndices.compute.value(), 0, &m_computeQueue);
	}
	if (familyIndices.transfer.has_value())
	{
		vkGetDeviceQueue(m_device, familyIndices.transfer.value(), 0, &m_transferQueue);
	}
}

/*
* Creates VMA allocator, responsible for managing a selection of memory pools and suballocating resources from them
*/
void Device::createAllocator()
{
	VmaAllocatorCreateInfo allocatorCreateInfo
	{
		.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT, // bda
		.physicalDevice = m_gpu,
		.device = m_device,
		.instance = m_instance->vk(),
		.vulkanApiVersion = VK_API_VERSION_1_4
	};
	VK_CHECK(vmaCreateAllocator(&allocatorCreateInfo, &m_allocator), "Failed to create Vulkan Memory Allocator");
}

/*
* Creates transfer command pool (used for one-shot transfer operations like buffer and image copying)
*/
void Device::createTransferCommandPool()
{
	VkCommandPoolCreateInfo commandPoolCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, // command buffers allocated from pool will be short-lived (one-shot behavior)
		.queueFamilyIndex = m_physicalDeviceInfo.queueFamilyIndices.transfer.value()
	};

	vkCreateCommandPool(m_device, &commandPoolCreateInfo, nullptr, &m_transferPool);
}

// create transient command pool out of graphics queue
void Device::createUploadCommandPool()
{
	VkCommandPoolCreateInfo commandPoolCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
		.queueFamilyIndex = m_physicalDeviceInfo.queueFamilyIndices.graphics.value()
	};
	VK_CHECK(vkCreateCommandPool(m_device, &commandPoolCreateInfo, nullptr, &m_uploadPool),
		"Failed to create upload command pool");
}

// creates image and view
Image Device::allocateImage(const ImageDesc& desc) const
{
	// map desc to vk struct
	VkImageCreateInfo imageCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.imageType = VK_IMAGE_TYPE_2D,
		.format = desc.format,
		.extent = { desc.width, desc.height, 1 },
		.mipLevels = desc.mipLevels,
		.arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.tiling = VK_IMAGE_TILING_OPTIMAL,
		.usage = desc.usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
	};

	VmaAllocationCreateInfo allocCreateInfo{ .flags = desc.allocFlags, .usage = VMA_MEMORY_USAGE_AUTO };

	// vma create image
	VkImage handle = VK_NULL_HANDLE;
	VmaAllocation allocation = nullptr;
	VmaAllocationInfo allocationInfo{};
	VK_CHECK(vmaCreateImage(m_allocator, &imageCreateInfo, &allocCreateInfo, &handle, &allocation, &allocationInfo),
		"Failed to create image");

	// create view
	VkImageViewCreateInfo viewCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = handle,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = desc.format,
		.subresourceRange =
		{
			.aspectMask = desc.aspect,
			.baseMipLevel = 0,
			.levelCount = desc.mipLevels, // mip chain
			.baseArrayLayer = 0,
			.layerCount = 1
		}
	};

	VkImageView viewHandle;
	VK_CHECK(vkCreateImageView(m_device, &viewCreateInfo, nullptr, &viewHandle), "Failed to create image view");

	// link up image struct info and return
	return Image(this, m_allocator, handle, viewHandle, allocation, desc, nullptr);
}

void Device::generateMipmaps(VkCommandBuffer cmd, VkImage image, const ImageDesc& desc) const
{
	int32_t width = static_cast<int32_t>(desc.width);
	int32_t height = static_cast<int32_t>(desc.height);

	for (uint32_t level = 1; level < desc.mipLevels; ++level)
	{
		// make previous level readable as the blit source
		transitionImageLayout(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);

		// divide by 2 to get next mip level width
		const int32_t nextWidth = std::max(width / 2, 1);
		const int32_t nextHeight = std::max(height / 2, 1);

		VkImageBlit blit
		{
			.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 },
			.srcOffsets = { { 0, 0, 0 }, { width, height, 1 } },
			.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 },
			.dstOffsets = { { 0, 0, 0 }, { nextWidth, nextHeight, 1 } },
		};
		vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

		width = nextWidth;
		height = nextHeight;
	}

	// levels 0..N-2 are now TRANSFER_SRC, the last level is still TRANSFER_DST
	transitionImageLayout(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, desc.layout,
		VK_IMAGE_ASPECT_COLOR_BIT, 0, desc.mipLevels - 1);
	transitionImageLayout(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, desc.layout,
		VK_IMAGE_ASPECT_COLOR_BIT, desc.mipLevels - 1, 1);
}

/*
* Queries and sets surface information for the surface and device
*/
const SurfaceInfo Device::GetSurfaceInfo() const
{
	SurfaceInfo surfaceInfo{};

	// query surface capabilities (extent, supported usage modes, etc.)
	VkSurfaceKHR surface = m_instance->GetSurface();
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_gpu, surface, &surfaceInfo.capabilities);

	// query supported surface formats {format, color space}
	uint32_t formatCount = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, surface, &formatCount, nullptr);
	surfaceInfo.formats.resize(formatCount);
	vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, surface, &formatCount, surfaceInfo.formats.data());

	// query supported present modes (FIFO, MAILBOX, IMMEDIATE)
	uint32_t modeCount = 0;
	vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, surface, &modeCount, nullptr);
	surfaceInfo.presentModes.resize(modeCount);
	vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, surface, &modeCount, surfaceInfo.presentModes.data());

	return surfaceInfo;
}

VkCommandBuffer Device::createCommandBuffer(bool begin) const
{
	VkCommandBufferAllocateInfo commandBufferAllocateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = m_uploadPool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, // will be directly submitted to queue
		.commandBufferCount = 1
	};

	VkCommandBuffer commandBuffer;
	vkAllocateCommandBuffers(m_device, &commandBufferAllocateInfo, &commandBuffer);

	if (!begin) return commandBuffer;

	VkCommandBufferBeginInfo beginInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT // hints that buffer will be submitted once then discarded
	};
	vkBeginCommandBuffer(commandBuffer, &beginInfo);
	return commandBuffer;
}

// ends and submits command buffer TODO: batching
void Device::endCommandBuffer(VkCommandBuffer commandBuffer) const
{
	vkEndCommandBuffer(commandBuffer);

	VkSubmitInfo submitInfo
	{
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &commandBuffer
	};
	vkQueueSubmit(m_graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
	vkQueueWaitIdle(m_graphicsQueue); // block until done
	vkFreeCommandBuffers(m_device, m_uploadPool, 1, &commandBuffer); // free command buffer after usage (one-shot)
}

/*
* Factory method for creating buffers
*/
Buffer Device::createBuffer(const BufferDesc& desc) const
{
	VkBufferCreateInfo bufferCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = desc.size,
		.usage = desc.usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE // only one queue will access this buffer at one time
	};

	VmaAllocationCreateInfo allocCreateInfo
	{
		.flags = desc.allocFlags,
		.usage = VMA_MEMORY_USAGE_AUTO, // let VMA figure out best memory type for use case
	};

	VkBuffer handle = VK_NULL_HANDLE;
	VmaAllocation allocation = nullptr;
	VmaAllocationInfo allocationInfo{};

	VK_CHECK(vmaCreateBuffer(m_allocator, &bufferCreateInfo, &allocCreateInfo, &handle, &allocation, &allocationInfo),
		"Failed to create buffer");

	return Buffer(m_allocator, handle, allocation, allocationInfo.size, allocationInfo.pMappedData, desc);
}

Buffer Device::createBuffer(const BufferDesc& desc, const void* data) const
{
	if (!data) return createBuffer(desc);

	BufferDesc stagingBufferDesc // staging buffer must have exposed handle and be host writable
	{
		.size = desc.size,
		.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
			VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
	};
	Buffer stagingBuffer = createBuffer(stagingBufferDesc);

	// copy data into staging buffer
	stagingBuffer.write(data, desc.size);

	// create destination buffer
	BufferDesc dstDesc = desc;
	dstDesc.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT; // append transfer destination usage to destination buffer
	Buffer dstBuffer = createBuffer(dstDesc);
	
	// record and submit copy command
	VkCommandBuffer commandBuffer = createCommandBuffer();

	VkBufferCopy copyRegion // specifies what region of buffer to copy
	{
		.srcOffset = 0,
		.dstOffset = 0,
		.size = desc.size
	};

	vkCmdCopyBuffer(commandBuffer, stagingBuffer.vk(), dstBuffer.vk(), 1, &copyRegion);

	endCommandBuffer(commandBuffer); // submit command buffer

	return dstBuffer;
}

/*
* Expands input buffer by addedSize and optionally expands it using new data
*/
void Device::resizeBuffer(Buffer& buffer, const VkDeviceSize addedSize, const void* data) const
{
	// create buffer with new desc
	BufferDesc addedBufferDesc
	{
		.size = addedSize,
		.usage = buffer.desc().usage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = 0
	};
	Buffer addedDataBuffer = createBuffer(addedBufferDesc, data);


	// create empty resized buffer to be copied into
	BufferDesc resizedBufferDesc
	{
		.size = buffer.desc().size + addedSize,
		.usage = buffer.desc().usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		.allocFlags = 0,
		.typeSize = buffer.desc().typeSize
	};

	Buffer resizedBuffer = createBuffer(resizedBufferDesc);

	// copy both into largerBuffer
	VkCommandBuffer commandBuffer = createCommandBuffer();

	VkBufferCopy copyRegionOld
	{
		.srcOffset = 0,
		.dstOffset = 0,
		.size = buffer.desc().size
	};
	VkBufferCopy copyRegionNew
	{
		.srcOffset = 0,
		.dstOffset = buffer.desc().size,
		.size = addedSize
	};

	vkCmdCopyBuffer(commandBuffer, buffer.vk(), resizedBuffer.vk(), 1, &copyRegionOld);
	vkCmdCopyBuffer(commandBuffer, addedDataBuffer.vk(), resizedBuffer.vk(), 1, &copyRegionNew);

	endCommandBuffer(commandBuffer);
	buffer = std::move(resizedBuffer);
}

Image Device::createImage(const ImageDesc& desc) const
{
	// create raw image
	Image image = allocateImage(desc);

	// transition from undefined to specified layout (all images start off undefined)
	VkCommandBuffer cmd = createCommandBuffer();
	transitionImageLayout(cmd, image.vk(), VK_IMAGE_LAYOUT_UNDEFINED, desc.layout, desc.aspect);
	endCommandBuffer(cmd);

	return image;
}

Image Device::createImage(const ImageDesc& desc, const void* data) const
{
	if (!data) return createImage(desc);

	BufferDesc stagingBufferDesc
	{
		.size = desc.size,
		.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
	};
	Buffer stagingBuffer = createBuffer(stagingBufferDesc);
	stagingBuffer.write(data, desc.size);

	// mip generation blits with linear filtering (format must support it before continuing)
	if (desc.mipLevels > 1)
	{
		VkFormatProperties props{};
		vkGetPhysicalDeviceFormatProperties(m_gpu, desc.format, &props);
		if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
			throw std::runtime_error("Image format does not support linear blits for mip generation");
	}

	// image desc gains transfer dst and transfer src
	ImageDesc allocDesc = desc;
	allocDesc.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	if (desc.mipLevels > 1) allocDesc.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	Image image = allocateImage(allocDesc);

	// transition to transfer dst optimal
	VkCommandBuffer cmd = createCommandBuffer();
	transitionImageLayout(cmd, image.vk(), VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, desc.aspect);

	// copy staging buffer to image
	VkBufferImageCopy region
	{
		.bufferOffset = 0,
		.bufferRowLength = 0,
		.bufferImageHeight = 0,
		.imageSubresource = { desc.aspect, 0, 0, 1 }, // mip 0 only
		.imageOffset = { 0, 0, 0 },
		.imageExtent = { desc.width, desc.height, 1 },
	};
	vkCmdCopyBufferToImage(cmd, stagingBuffer.vk(), image.vk(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

	if (desc.mipLevels > 1)
	{
		generateMipmaps(cmd, image.vk(), desc);
	}
	else // if finished with mip chain transition back to initial layout
	{
		transitionImageLayout(cmd, image.vk(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, desc.layout, desc.aspect);
	}

	endCommandBuffer(cmd);
	return image;
}

/*
* Transitions image layout (does not take Image wrapper class so it can be used with swapchain images)
*/
void Device::transitionImageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
	VkImageAspectFlags aspectMask, uint32_t baseMipLevel, uint32_t levelCount) const
{
	// set stages to 0 and figure out what kind of stages and access are required depending on layouts
	VkPipelineStageFlags2 srcStage, dstStage = 0;
	VkAccessFlags2 srcAccess, dstAccess = 0;

	switch (oldLayout)
	{
		case VK_IMAGE_LAYOUT_UNDEFINED:
			srcStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT; // barrier does not need to wait on any stages before proceeding
			srcAccess = 0; // no writes must be flushed either
			break;
		case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
			srcStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT; // barrier must wait until transfer stage has completed before allowing subsequent commands to execute
			srcAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT; // ensure transfer writes have been flushed to cache once we leave this stage
			break;
		case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
			srcStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT; // barrier must wait until transfer stage has completed
			srcAccess = VK_ACCESS_2_TRANSFER_READ_BIT; // transfer reads shouldn't produce dirty caches to flush but listed here for correctness
			break;
		case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
			srcStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT; // barrier should wait until color output operations have completed before allowing subsequent commands to execute
			srcAccess = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT; // color output writes should be flushed to cache
			break;
		case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
		case VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL:
			srcStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; // barrier should wait until shader read operations have completed
			srcAccess = VK_ACCESS_2_SHADER_READ_BIT; // shader reads shouldn't produce dirty caches to flush either
			break;
		default:
			srcStage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; // worst case wait until all commands have finished executing
			srcAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT; // flush all caches
			break;
	}

	switch (newLayout)
	{
		case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
			dstStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT; // wait until barrier has completed before performing transfer operations
			dstAccess = VK_ACCESS_2_TRANSFER_WRITE_BIT; // ensure transfer write cache is invalidated
			break;
		case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
			dstStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT; // wait until barrier has completed before performing transfer operations
			dstAccess = VK_ACCESS_2_TRANSFER_READ_BIT; // ensure that transfer read operations have completed
			break;
		case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
		case VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL:
			dstStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; // wait until barrier before performing shader read operations
			dstAccess = VK_ACCESS_2_SHADER_READ_BIT; // ensure that read cache is flushed before reading
			break;
		case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
			dstStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT; // wait until barrier before performing color attachment operations
			dstAccess = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT; // ensure that write and read cache are flushed
			break;
		case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
			dstStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT; // wait until barrier everything before this point has completed
			dstAccess = 0;
			break;
		case VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL:
			dstStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
				VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
			dstAccess = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
				VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
			break;
		default:
			dstStage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
			dstAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
			break;
	}

	VkImageMemoryBarrier2 imageBarrier
	{
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
		.srcStageMask = srcStage,
		.srcAccessMask = srcAccess,
		.dstStageMask = dstStage,
		.dstAccessMask = dstAccess,
		.oldLayout = oldLayout,
		.newLayout = newLayout,
		.image = image,
		.subresourceRange = { aspectMask, baseMipLevel, levelCount, 0, 1 },
	};
	VkDependencyInfo dependencyInfo =
	{
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.imageMemoryBarrierCount = 1,
		.pImageMemoryBarriers = &imageBarrier
	};
	vkCmdPipelineBarrier2(cmd, &dependencyInfo);
}