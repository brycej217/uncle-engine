#pragma once

#include "instance.h"
#include "device.h"
#include "swapchain.h"

struct GLFWwindow;

/*
* Class which encapsulates rendering functionality via Vulkan
*/
class Renderer
{
public:
	void Init(GLFWwindow* const window);

private:
	Instance m_instance;
	Device m_device;
	Swapchain m_swapchain;
};