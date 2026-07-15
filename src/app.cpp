#include <GLFW/glfw3.h>

#include <chrono>

#include "app.h"

/*
* Initialize app
*/
void App::Init()
{
	createWindow(WINDOW_WIDTH, WINDOW_HEIGHT);
	m_instance.Init(m_window);
	m_device.Init(&m_instance);
	m_resources.Init(&m_device);
	m_scene.Init(&m_resources);

	// load scene
	m_scene.LoadScene("C:/Users/bryce/OneDrive/Desktop/Assets/StanfordDragon.glb");
	m_renderer.Init(m_window, &m_instance, &m_device);
	m_renderer.createMeshResources(m_scene.GetMeshes());
}

/*
* Main engine loop runs until glfw determines window closing event
*/
void App::Run()
{
	auto previousTime = std::chrono::steady_clock::now();

	while (!glfwWindowShouldClose(m_window))
	{
		auto currentTime = std::chrono::steady_clock::now();
		std::chrono::duration<float> deltaDuration = currentTime - previousTime;
		float deltaTime = deltaDuration.count();
		previousTime = currentTime;

		glfwPollEvents();
		m_renderer.Update(deltaTime);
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