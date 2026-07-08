#include <iostream>
#include <array>
#include <set>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "instance.h"
#include "utils.h"

void Instance::Init(GLFWwindow* const window)
{
	createInstance();
	createSurface(window);
}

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
void Instance::createInstance()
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

void Instance::createSurface(GLFWwindow* window)
{
	VK_CHECK(glfwCreateWindowSurface(m_instance, window, nullptr, &m_surface), "Failed to create window surface");
}

/*
* Callback function called by the debug layer to display error/warning messages.
* Note: VKAPI_ATTR (specifies platform-specific function attributes determining how args may be passed to the function)
*		VKAPI_CALL (specifies platform-specific calling convention that might deterine how information is passed between caller and callee)
*/
VKAPI_ATTR VkBool32 VKAPI_CALL Instance::debugCallback(
	VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT type,
	const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData)
{
	DBG_PRINT("Khronos Validation Layer: %s\n", pCallbackData->pMessage); // call debug macro to print message passed in by callback data
	return VK_FALSE;
}
