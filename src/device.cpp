#include <iostream>
#include <vector>
#include <set>

#define VMA_IMPLEMENTATION // device.cpp will be vma implementation file TODO: move to extern file

#include "device.h"
#include "instance.h"
#include "utils.h"

void Device::Init(const Instance& instance)
{
	selectPhysicalDevice(instance);
	createLogicalDevice();
	createAllocator(instance);
	createTransferCommandPool();
}

/*
* Query and select best physical device on machine which implements Vulkan and supports required features/extensions.
*/
void Device::selectPhysicalDevice(const Instance& instance)
{
	// enumerate physical devices exposed by ICD's
	VkInstance vulkanInstance = instance.vk();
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

			GetSurfaceInfo(instance); // use surface info method to query surface capabilities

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
	VkPhysicalDeviceVulkan12Features enabled12
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
		.pNext = &enabled13,
	};
	VkPhysicalDeviceFeatures2 enabledFeatures2
	{
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
		.pNext = &enabled12,
		.features = 
		{
			.samplerAnisotropy = VK_TRUE // sharpens textures viewed at steep angles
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
void Device::createAllocator(const Instance& instance)
{
	VmaAllocatorCreateInfo allocatorCreateInfo
	{
		.flags = 0, // no need for additional flag options for now
		.physicalDevice = m_gpu,
		.device = m_device,
		.instance = instance.vk(),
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

/*
* Queries and sets surface information for the surface and device
*/
const SurfaceInfo& Device::GetSurfaceInfo(const Instance& instance)
{
	// store surface capabilities (extent, supported usage modes, etc.)
	VkSurfaceKHR surface = instance.GetSurface();
	vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_gpu, surface, &m_surfaceInfo.capabilities);

	// store supported surface formats {format, color space}
	uint32_t formatCount = 0;
	vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, surface, &formatCount, nullptr);
	m_surfaceInfo.formats.resize(formatCount);
	vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, surface, &formatCount, m_surfaceInfo.formats.data());

	// store supported present modes (FIFO, MAILBOX, IMMEDIATE)
	uint32_t modeCount = 0;
	vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, surface, &modeCount, nullptr);
	m_surfaceInfo.presentModes.resize(modeCount);
	vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, surface, &modeCount, m_surfaceInfo.presentModes.data());

	return m_surfaceInfo;
}

VkCommandBuffer Device::createCommandBuffer(bool begin)
{
	VkCommandBufferAllocateInfo commandBufferAllocateInfo
	{
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = m_transferPool, // allocate from transfer command pool memory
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
void Device::endCommandBuffer(VkCommandBuffer commandBuffer)
{
	vkEndCommandBuffer(commandBuffer);

	VkSubmitInfo submitInfo
	{
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &commandBuffer
	};
	vkQueueSubmit(m_transferQueue, 1, &submitInfo, VK_NULL_HANDLE);
	vkQueueWaitIdle(m_transferQueue); // block until done
	vkFreeCommandBuffers(m_device, m_transferPool, 1, &commandBuffer); // free command buffer after usage (one-shot)
}

/*
* Factory method for creating buffers
*/
Buffer Device::createBuffer(const BufferDesc& desc)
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

	return Buffer(m_allocator, handle, allocation, allocationInfo.size, allocationInfo.pMappedData);
}

Buffer Device::createBuffer(const BufferDesc& desc, void* data)
{
	if (!data) return Buffer{};

	BufferDesc stagingBufferDesc // staging buffer must have exposed handle and be host writable
	{
		.size = desc.size,
		.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		.allocFlags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
			VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
	};
	Buffer stagingBuffer = createBuffer(stagingBufferDesc);

	// copy data into staging buffer
	std::memcpy(stagingBuffer.map(), data, desc.size);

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