#include <GLFW/glfw3.h>

#include <chrono>
#include <vector>

#include "app.h"
#include "structs.h"
#include "config.h"
#include "terrain.h"

/*
* Initialize app
*/
void App::Init()
{
	createWindow(WINDOW_WIDTH, WINDOW_HEIGHT);
	m_instance.Init(m_window);
	m_device.Init(&m_instance);
	m_camera.Init(m_window);
	m_assets.Init(&m_device);
	m_scene.Init(&m_assets);
	m_renderer.Init(m_window, &m_instance, &m_device, &m_assets);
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
	std::vector<GPUInstance> instances;
	for (auto& path : config::assetPaths)
	{
		// load asset and spawn using handle
		Handle<Model> handle = m_assets.Load(path);
		m_scene.Spawn(handle, glm::mat4x4{ 1.0f }, instances);
	}
	Handle<Model> terrain = m_assets.Register("terrain", terrain::BuildModel());

	m_assets.CreateGPUBuffers();
	m_renderer.CreateDescriptorSets(m_assets.GetItems<GPUTexture>());

	m_renderer.GenerateTerrain(Handle<GPUMesh>{ m_assets.Get(terrain)->parts[0].mesh });

	// make gpu resources visible (flush)
	m_scene.Spawn(terrain, glm::translate(glm::mat4(1.0f), { 0.0f, 50.0f, 0.0f }), instances);

	m_assets.CreateGPUInstanceBuffer(instances);

	//m_renderer.GenerateTerrain(drawGlobals, drawItems.back()); // terrain is last mesh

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
		m_renderer.Render(instances);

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
