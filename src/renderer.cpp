#include "renderer.h"

void Renderer::Init(GLFWwindow* window)
{
	m_instance.Init(window);
	m_device.Init(m_instance);
	m_swapchain.Init(window);
}