#include <GLFW/glfw3.h>

#include <chrono>
#include <vector>

#include "app.h"
#include "structs.h"

/*
* Initialize app
*/
void App::Init()
{
	createWindow(WINDOW_WIDTH, WINDOW_HEIGHT);
	m_instance.Init(m_window);
	m_device.Init(&m_instance);
	m_resources.Init(&m_device);
	m_scene.Init(&m_device, &m_resources);
	m_renderer.Init(m_window, &m_instance, &m_device);
}

/*
* Main engine loop runs until glfw determines window closing event
*/
void App::Run()
{
	auto previousTime = std::chrono::steady_clock::now();

	// load scene and create descriptor sets based on draw data
	//m_scene.LoadGLTF("C:/Users/bryce/OneDrive/Desktop/Assets/glTF-Sample-Assets/Models/Sponza/glTF/Sponza.gltf");
	//m_scene.LoadGLTF("C:/Users/bryce/OneDrive/Desktop/Assets/stanford_dragon.glb");
	m_scene.LoadGLTF("C:/Users/bryce/OneDrive/Desktop/Assets/glTF-Sample-Assets/Models/SciFiHelmet/glTF/SciFiHelmet.gltf");
	m_renderer.CreateDescriptorSets(m_scene.GetDrawGlobals());

	// retrieve draw globals and items once at scene load time
	const auto& drawGlobals = m_scene.GetDrawGlobals();
	const auto& drawItems = m_scene.GetDrawItems();

	while (!glfwWindowShouldClose(m_window))
	{
		// get frame delta time
		auto currentTime = std::chrono::steady_clock::now();
		std::chrono::duration<float> deltaDuration = currentTime - previousTime;
		float deltaTime = deltaDuration.count();
		previousTime = currentTime;

		glfwPollEvents();

		// renderer draw items retrieved from scene
		m_renderer.Update(deltaTime);
		m_renderer.Render(drawGlobals, drawItems);
	}
}

/*
* Create and store window using GLFW
*/
void App::createWindow(uint32_t width, uint32_t height)
{
	glfwInit();
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	m_window = glfwCreateWindow(static_cast<int>(width), static_cast<int>(height),
		"UncleEngine", nullptr, nullptr);

	glfwSetWindowUserPointer(m_window, this);
}