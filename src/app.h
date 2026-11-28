#pragma once

#define WINDOW_WIDTH 3840
#define WINDOW_HEIGHT 2160

#include <cstdint>

#include "instance.h"
#include "device.h"
#include "renderer.h"
#include "camera.h"
#include "assets.h"
#include "scene.h"

struct GLFWwindow;

/*
* Application owns all engine systems:
* Window
* Vulkan Instance
* Vulkan Device
* Resource Manager
* Renderer
* Loader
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
	Camera m_camera;
	Renderer m_renderer;
	Assets m_assets;
	Scene m_scene;

	void createWindow(uint32_t width, uint32_t height);
	void scatterAssets(std::vector<ScatterAsset>& scatter);
	void scatterLocalAssets(std::vector<ScatterAsset>& local);
};