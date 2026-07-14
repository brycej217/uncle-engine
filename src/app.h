#pragma once

#define WINDOW_WIDTH 1920
#define WINDOW_HEIGHT 1080

#include <cstdint>

#include "renderer.h"
#include "scene.h"

struct GLFWwindow;

/*
* Application owns all engine systems:
* Vulkan instance, Vulkan device,
*/
class App
{
public:
	void Init();
	void Run();

private:
	GLFWwindow* m_window = nullptr;
	Scene m_scene;
	Renderer m_renderer;

	void createWindow(uint32_t width, uint32_t height);
};