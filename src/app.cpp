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

	// load scene
	m_scene.ParseScene("C:/Users/bryce/OneDrive/Desktop/Assets/StanfordDragon.glb");
	m_renderer.Init(m_window, &m_instance, &m_device);
}

/*
* Main engine loop runs until glfw determines window closing event
*/
void App::Run()
{
	auto previousTime = std::chrono::steady_clock::now();

	while (!glfwWindowShouldClose(m_window))
	{
		// get frame delta time
		auto currentTime = std::chrono::steady_clock::now();
		std::chrono::duration<float> deltaDuration = currentTime - previousTime;
		float deltaTime = deltaDuration.count();
		previousTime = currentTime;

		glfwPollEvents();

		// obtain object data from scene and construct draw items
		std::vector<ResourceHandle<Mesh>> meshes = m_scene.GetMeshes();
		std::vector<ResourceHandle<Texture>> textures = m_scene.GetTextures();
		std::vector<DrawItem> drawItems(meshes.size());
		for (uint32_t i = 0; i < meshes.size(); ++i)
		{
			drawItems[i].mesh = meshes[i].Get();
		};
		for (uint32_t i = 0; i < textures.size(); ++i)
		{
			drawItems[i].texture = textures[i].Get();
		}

		// upload draw items to renderer
		m_renderer.Update(deltaTime);
		m_renderer.Render(drawItems);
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