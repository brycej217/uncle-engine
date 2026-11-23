#include <GLFW/glfw3.h>

#include <chrono>
#include <vector>

#include "app.h"
#include "structs.h"
#include "config.h"

/*
* Initialize app
*/
void App::Init()
{
	createWindow(WINDOW_WIDTH, WINDOW_HEIGHT);
	m_instance.Init(m_window);
	m_device.Init(&m_instance);
	m_resources.Init(&m_device);
	m_loader.Init(&m_device, &m_resources);
	m_camera.Init(m_window);
	m_renderer.Init(m_window, &m_instance, &m_device);
}

/*
* Main engine loop runs until glfw determines window closing event
*/
void App::Run()
{
	auto previousTime = std::chrono::steady_clock::now();

	// fps tracking accumulators
	float fpsAccumulator = 0.0f; // seconds elapsed since last title update
	uint32_t frameCount = 0;

	// load assets and create gpu resources
	for (auto& path : config::assetPaths)
	{
		m_loader.Load(path);
	}
	m_renderer.CreateDescriptorSets(m_loader.GetDrawGlobals());

	// retrieve draw globals and items once at scene load time
	const auto& drawGlobals = m_loader.GetDrawGlobals();
	const auto& drawItems = m_loader.GetDrawItems();

	m_renderer.GenerateTerrain(drawGlobals, drawItems.back()); // terrain is last mesh

	while (!glfwWindowShouldClose(m_window))
	{
		// get frame delta time
		auto currentTime = std::chrono::steady_clock::now();
		std::chrono::duration<float> deltaDuration = currentTime - previousTime;
		float deltaTime = deltaDuration.count();
		previousTime = currentTime;

		fpsAccumulator += deltaTime;
		++frameCount;
		if (fpsAccumulator >= 1.0f) // if more than a second has passed since last update
		{
			float fps = frameCount / fpsAccumulator;
			float msPerFrame = 1000.0f * fpsAccumulator / frameCount;

			char title[64];
			std::snprintf(title, sizeof(title), "UncleEngine - %.1f FPS (%.2f ms)", fps, msPerFrame);
			glfwSetWindowTitle(m_window, title);

			fpsAccumulator = 0.0f;
			frameCount = 0;
		}

		glfwPollEvents();
		m_camera.processInput(m_window, deltaTime);

		// renderer draw items retrieved from scene
		m_renderer.Update(&m_camera, deltaTime);
		m_renderer.Render(drawGlobals, drawItems);

		// exit condition
		if (glfwGetKey(m_window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
		{
			glfwSetWindowShouldClose(m_window, 1);
		}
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
