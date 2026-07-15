#pragma once

#define WINDOW_WIDTH 1920
#define WINDOW_HEIGHT 1080

#include <cstdint>

#include "instance.h"
#include "device.h"
#include "resource_manager.h"
#include "renderer.h"
#include "scene.h"

struct GLFWwindow;

/*
* Application owns all engine systems:
* Window
* Vulkan Instance
* Vulkan Device
* Resource Manager
* Renderer
* Scene
*/
class App
{
public:
	void Init();
	void Run();

private:
	GLFWwindow* m_window = nullptr;
	Instance m_instance;
	Device m_device;
	ResourceManager m_resources;

	Scene m_scene;
	Renderer m_renderer;

	void createWindow(uint32_t width, uint32_t height);
};