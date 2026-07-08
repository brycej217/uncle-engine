#include "renderer.h"

void Renderer::Init(GLFWwindow* const window)
{
	m_instance.Init(window);
	m_device.Init(m_instance);
	m_swapchain.Init(window, m_instance, m_device);
}