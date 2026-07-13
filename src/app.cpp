#include <GLFW/glfw3.h>

#include "app.h"

/*
* Initialize app
*/
void App::Init()
{
	createWindow(WINDOW_WIDTH, WINDOW_HEIGHT);
	m_renderer.Init(m_window);
}

/*
* Main engine loop runs until glfw determines window closing event
*/
void App::Run()
{
	while (!glfwWindowShouldClose(m_window))
	{
		glfwPollEvents();
		m_renderer.Render();
	}
}

/*
* Create and store window using GLFW
* TODO: understand glfw
*/
void App::createWindow(uint32_t width, uint32_t height)
{
	glfwInit();
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	m_window = glfwCreateWindow(static_cast<int>(width), static_cast<int>(height),
		"UncleEngine", nullptr, nullptr);

	glfwSetWindowUserPointer(m_window, this);
}