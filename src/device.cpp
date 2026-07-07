#include <iostream>
#include <array>

#include <GLFW/glfw3.h>

#include "device.h"
#include "utils.h"

/*
* Creates VkInstance: handle which maintains state for Vulkan application.
* Tracks which ICDs (Installable Client Driver) application is connected to, active layers
* enabled extensions, application information, and dispatch tables of function pointers.
* 
* Steps:
* 1. Query supported instance extensions and store names in list
* 2. Create list of requested instance extensions
*	2.5a If debug is enabled, enable debug utils extensions
*	2.5b Validate and enable validation layer
*	2.5c Setup debug messenger with debug callback
* 3. Ensure all requested extensions are available
* 4. Create instance and store handle
*/
void Device::createInstance()
{
	// define instance information structs
	VkApplicationInfo appInfo
	{
		.pApplicationName = "UncleEngine",
		.applicationVersion = VK_MAKE_VERSION(1, 0, 0),
		.pEngineName = nullptr,
		.engineVersion = VK_MAKE_VERSION(1, 0, 0),
		.apiVersion = VK_API_VERSION_1_4
	};

	VkInstanceCreateInfo instanceCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		.pApplicationInfo = &appInfo
	};

	// query supported instance extensions and store names in list
	uint32_t extensionCount{ 0 };
	vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
	if (extensionCount)
	{
		std::vector<VkExtensionProperties> extensions(extensionCount);
		if (vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data()) == VK_SUCCESS)
		{
			for (auto& extension : extensions)
			{
				m_supportedInstanceExtensions.push_back(extension.extensionName);
			}
		}
	}

	// create list of requested instance extensions starting with glfw extensions
	uint32_t glfwExtensionCount = 0;
	auto glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
	std::vector<const char*> requestedInstanceExtensions(glfwExtensions, glfwExtensions + glfwExtensionCount); // construct vector from glfw extensions (first, last)
	
	// request instance extensions
	requestedInstanceExtensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME); // required for rendering to platform agnostic surfaces (i.e. not a headless engine)

	// if in debug build enable debug utils extensions, validate and enable validation layer, and setup debug messenger
#ifndef NDEBUG
	requestedInstanceExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME); // required for enabling debug utility layers

	// query supported layers for khronos validation layer
	const char* validationLayerName = "VK_LAYER_KHRONOS_validation";

	uint32_t instanceLayerCount;
	vkEnumerateInstanceLayerProperties(&instanceLayerCount, nullptr);
	std::vector<VkLayerProperties> instanceLayerProperties(instanceLayerCount);
	vkEnumerateInstanceLayerProperties(&instanceLayerCount, instanceLayerProperties.data());

	bool validationLayerPresent = false;
	for (auto& layer : instanceLayerProperties)
	{
		if (strcmp(layer.layerName, validationLayerName) == 0)
		{
			validationLayerPresent = true;
			break;
		}
	}

	// if layer present update instance create info with validation layer info
	if (validationLayerPresent)
	{
		instanceCreateInfo.ppEnabledLayerNames = &validationLayerName;
		instanceCreateInfo.enabledLayerCount = 1;
	}

	// set validation settings and create debug messenger
	constexpr std::array enabledValidationFeatures
	{
		VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT,
		VK_VALIDATION_FEATURE_ENABLE_BEST_PRACTICES_EXT,
		VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT
	};

	VkValidationFeaturesEXT validationFeatures
	{
		.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
		.enabledValidationFeatureCount = static_cast<uint32_t>(enabledValidationFeatures.size()),
		.pEnabledValidationFeatures = enabledValidationFeatures.data(),
		.disabledValidationFeatureCount = 0,
		.pDisabledValidationFeatures = nullptr
	};

	VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo
	{
		.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
		.pNext = &validationFeatures, // link enabled validation features to create info
		.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT // enable verbose messaging of all vulkan events
						   | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
						   | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
		.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
					   | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
					   | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
		.pfnUserCallback = debugCallback, // pass in debug callback function pointer to be called by validation layer
		.pUserData = nullptr,
	};

	instanceCreateInfo.pNext = &debugCreateInfo;
#endif

	// ensure all requested extensions are supported and add them to extension list
	std::vector<const char*> extensions;
	for (auto requestedExtension : requestedInstanceExtensions)
	{
		if (std::find(m_supportedInstanceExtensions.begin(), m_supportedInstanceExtensions.end(), requestedExtension) == m_supportedInstanceExtensions.end())
		{
			std::cerr << "Enabled instance extension \"" << requestedExtension << "\" is not present at instance level";
		}
		else
		{
			extensions.push_back(requestedExtension);
		}
	}
	instanceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size()); // update instance create info struct
	instanceCreateInfo.ppEnabledExtensionNames = extensions.data();

	// create instance
	VK_CHECK(vkCreateInstance(&instanceCreateInfo, nullptr, &m_instance), "Instance creation failed!");

#ifndef NDEBUG
	// after instance creation, ICDs have now been linked and valid debug utils function can be searched for and found
	auto fn = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(m_instance, "vkCreateDebugUtilsMessengerEXT"));

	if (!fn)
	{
		std::cerr << "Failed to load vkCreateDebugUtilsMEssengerEXT\n";
		return;
	}

	VK_CHECK(fn(m_instance, &debugCreateInfo, nullptr, &m_debugMessenger), "Failed to create debug messenger\n");
#endif
}

/*
* Create logical device which encapsulates Vulkan application's session with physical hardware on machine.
* Query and select best physical device on machine which implements Vulkan and supports required features/extensions.
*/
void Device::selectPhysicalDevice()
{
	// enumerate physical devices exposed by ICD's
	uint32_t physicalDeviceCount = 0;
	vkEnumeratePhysicalDevices(m_instance, &physicalDeviceCount, nullptr);
	std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
	vkEnumeratePhysicalDevices(m_instance, &physicalDeviceCount, physicalDevices.data());

	// query physical device properties, features, extensions, queue families, and determine best gpu
	for (auto& gpu : physicalDevices)
	{
		// query physical device properties (supported API version, device type, limits, etc.)
		VkPhysicalDeviceProperties2 physicalDeviceProperties2{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 }; // TODO: query chain
		vkGetPhysicalDeviceProperties2(gpu, &physicalDeviceProperties2);

		// query available features (toggleable functionality the gpu can optionally do that might change driver code paths)
		VkPhysicalDeviceVulkan12Features features12
		{
			.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
			.pNext = nullptr, // TODO: keep chaining up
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
			m_physicalDeviceProperties =
			{
				.properties = physicalDeviceProperties2,
				.memoryProperties = memoryProperties,
				.formatProperties = formatProperties
			};
			return;
		}
	}
}

/*
* Callback function called by the debug layer to display error/warning messages.
* Note: VKAPI_ATTR (specifies platform-specific function attributes determining how args may be passed to the function)
*		VKAPI_CALL (specifies platform-specific calling convention that might deterine how information is passed between caller and callee)
*/
VKAPI_ATTR VkBool32 VKAPI_CALL Device::debugCallback(
	VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type, 
	const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData)
{
	DBG_PRINT("Khronos Validation Layer: %s\n", pCallbackData->pMessage); // call debug macro to print message passed in by callback data
	return VK_FALSE;
}
