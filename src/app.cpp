#include <GLFW/glfw3.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "app.h"
#include "structs.h"
#include "config.h"
#include "terrain.h"

namespace
{
	const std::string kAssetRoot = "C:/Users/bryce/OneDrive/Desktop/Assets/";
}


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


void App::Run()
{
	std::vector<GPUInstance> instances;

	// 1. load (anything that adds meshes, materials, etc must happen before gpu upload)
	loadSceneAssets(instances);
	Handle<Model> terrain = loadTerrain();
	std::vector<ScatterAsset> scatter = loadScatterRules();
	loadEnvironment();
	loadTerrainMaterial();

	// 2. upload gpu tables + bindless descriptors
	m_assets.CreateGPUBuffers();
	m_renderer.CreateDescriptorSets(m_assets.GetItems<GPUTexture>());

	// 3. build: terrain + scatter slots
	buildWorld(terrain, std::move(scatter), instances);
	m_assets.CreateGPUInstanceBuffer(instances);
	m_renderer.CreateDrawBuffers(instances);

	// 4. run
	mainLoop();
}

void App::createWindow(uint32_t width, uint32_t height)
{
	glfwInit();
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	m_window = glfwCreateWindow(static_cast<int>(width), static_cast<int>(height),
		"UncleEngine", nullptr, nullptr);

	glfwSetWindowUserPointer(m_window, this);
}


void App::loadSceneAssets(std::vector<GPUInstance>& instances)
{
	for (auto& path : config::assetPaths)
	{
		Handle<Model> handle = m_assets.Load(path);
		m_scene.Spawn(handle, glm::mat4x4{ 1.0f }, instances);
	}
}


// load flat cpu terrain model for gpu work later
Handle<Model> App::loadTerrain()
{
	using namespace terrain;
	Handle<Model> handle = m_assets.Register("terrain", BuildModel(), false);

	Handle<GPUMesh> mesh{ m_assets.Get(handle)->parts[0].mesh };
	Handle<GPUMaterial> material{ m_assets.Get(handle)->parts[0].material };

	const glm::vec3 halfExtent{ kSize * 0.5f, kAmplitude * 0.5f, kSize * 0.5f };
	m_assets.SetMeshBounds(mesh, halfExtent, glm::length(halfExtent) * 1.05f);
	m_assets.SetMaterialFlag(material, MATERIAL_TERRAIN);

	return handle;
}


// load each scatter rule
std::vector<ScatterAsset> App::loadScatterRules()
{
	std::vector<ScatterAsset> scatter;

	const float kRockSpacing = 100.0f;
	const float kRockRange = 2500.0f;
	const float kRockScale = 1.5f;
	const float kRockScaleFactor = 2.0f;
	
	Handle<Model> rock1 = m_assets.Load(kAssetRoot + "terrain/rock1.glb");
	m_scene.AddScatter(rock1, ScatterAsset
		{
			.slopeBand = { 0.10f, 0.20f, 0.70f, 0.85f },
			.heightBand = { -1.0f, -0.99f, 0.5f, 0.7f },
			.spacing = kRockSpacing,
			.range = kRockRange,
			.scaleMin = kRockScale,
			.scaleMax = kRockScale * kRockScaleFactor,
			.alignToNormal = 0.8f,
			.sink = 0.5f,
			.seed = 119,
		}, scatter);

	Handle<Model> rock2 = m_assets.Load(kAssetRoot + "terrain/rock2.glb");
	m_scene.AddScatter(rock2, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.5f, 0.7f },
			.spacing = kRockSpacing,
			.range = kRockRange,
			.scaleMin = kRockScale,
			.scaleMax = kRockScale * kRockScaleFactor,
			.alignToNormal = 0.8f,
			.sink = 0.5f,
			.seed = 116,
		}, scatter);

	Handle<Model> rock3 = m_assets.Load(kAssetRoot + "terrain/rock_pile1.glb");
	m_scene.AddScatter(rock3, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.5f, 0.7f },
			.spacing = kRockSpacing,
			.range = kRockRange,
			.scaleMin = kRockScale,
			.scaleMax = kRockScale * kRockScaleFactor,
			.alignToNormal = 0.8f,
			.sink = 0.5f,
			.seed = 114,
		}, scatter);

	Handle<Model> rock4 = m_assets.Load(kAssetRoot + "terrain/rock_pile2.glb");
	m_scene.AddScatter(rock4, ScatterAsset
		{
			.slopeBand = { 0.10f, 0.20f, 0.70f, 0.85f },
			.heightBand = { -1.0f, -0.99f, 0.5f, 0.7f },
			.spacing = kRockSpacing,
			.range = kRockRange,
			.scaleMin = kRockScale,
			.scaleMax = kRockScale * kRockScaleFactor,
			.alignToNormal = 0.8f,
			.sink = 0.5f,
			.seed = 111,
		}, scatter);

	const float kTreeSpacing = 60.0f;
	const float kTreeRange = 10000.0f;

	Handle<Model> tree = m_assets.Load(kAssetRoot + "terrain/fir_tree.glb");
	m_scene.AddScatter(tree, ScatterAsset
	{
		.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
		.heightBand = { -1.0f, -0.99f, 0.55f, 0.56f },
		.spacing = kTreeSpacing,
		.range = kTreeRange,
		.scaleMin = 5.0f,
		.scaleMax = 12.0f,
		.alignToNormal = 0.0f,
		.sink = 0.05f,
		.seed = 22,
	}, scatter);

	Handle<Model> tree2 = m_assets.Load(kAssetRoot + "terrain/fir_tree2.glb");
	m_scene.AddScatter(tree2, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.55f, 0.56f },
			.spacing = kTreeSpacing,
			.range = kTreeRange,
			.scaleMin = 5.0f,
			.scaleMax = 12.0f,
			.alignToNormal = 0.0f,
			.sink = 0.05f,
			.seed = 33,
		}, scatter);

	Handle<Model> nobleFir = m_assets.Load(kAssetRoot + "terrain/noble_fir_tree.glb");
	m_scene.AddScatter(nobleFir, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.55f, 0.56f },
			.spacing = kTreeSpacing,
			.range = kTreeRange,
			.scaleMin = 5.0f,
			.scaleMax = 12.0f,
			.alignToNormal = 0.0f,
			.sink = 0.05f,
			.seed = 44,
		}, scatter);

	Handle<Model> dead = m_assets.Load(kAssetRoot + "terrain/dead.glb");
	m_scene.AddScatter(dead, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.55f, 0.56f },
			.spacing = kTreeSpacing * 3,
			.range = kTreeRange,
			.scaleMin = 12.0f,
			.scaleMax = 15.0f,
			.alignToNormal = 0.0f,
			.sink = 0.05f,
			.seed = 55,
		}, scatter);

	Handle<Model> dead2 = m_assets.Load(kAssetRoot + "terrain/dead2.glb");
	m_scene.AddScatter(dead2, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.06f, 0.13f },
			.heightBand = { -1.0f, -0.99f, 0.55f, 0.56f },
			.spacing = kTreeSpacing * 3,
			.range = kTreeRange,
			.scaleMin = 12.0f,
			.scaleMax = 15.0f,
			.alignToNormal = 0.0f,
			.sink = 0.05f,
			.seed = 66,
		}, scatter);

	Handle<Model> grass = m_assets.Load(kAssetRoot + "terrain/fern_grass.glb");
	m_scene.AddScatter(grass, ScatterAsset
		{
			.slopeBand = { -1.0f, -0.99f, 0.15f, 0.25f },
			.heightBand = { -1.0f, -0.99f, 0.35f, 0.45f },
			.spacing = 7.5f,
			.range = 500.0f,
			.scaleMin = 1.0f,
			.scaleMax = 1.2f,
			.alignToNormal = 0.3f,
			.sink = 0.05f,
			.seed = 202,
		}, scatter);

	return scatter;
}


// load hdr sky and set variables in renderer
void App::loadEnvironment()
{
	Handle<GPUTexture> env = m_assets.LoadEnvironment(kAssetRoot + "sky2.hdr");
	m_renderer.SetEnvironment(env.index, float(m_assets.EnvironmentMapMipLevels() - 1));
}

// create terrain texture layers
void App::loadTerrainMaterial()
{
	const std::string root = kAssetRoot + "terrain/";
	TerrainLayer sand = m_assets.LoadTerrainLayer(root + "sandy_gravel_4k.gltf", 4.0f);
	TerrainLayer grass = m_assets.LoadTerrainLayer(root + "rocky_terrain_02_4k.gltf", 3.0f);
	TerrainLayer dirt = m_assets.LoadTerrainLayer(root + "sparse_grass_4k.gltf", 3.0f);
	TerrainLayer rock = m_assets.LoadTerrainLayer(root + "seaside_rock_4k.gltf", 8.0f);
	TerrainLayer snow = m_assets.LoadTerrainLayer(root + "snow_02_4k.gltf", 6.0f);

	m_assets.SetTerrainMaterial(TerrainMaterial{ { dirt, grass, snow, rock, snow } });
}

// build terrain on GPU and allocate scatter asset slots
void App::buildWorld(Handle<Model> terrain, std::vector<ScatterAsset> scatter, std::vector<GPUInstance>& instances)
{
	m_renderer.GenerateTerrain(Handle<GPUMesh>{ m_assets.Get(terrain)->parts[0].mesh });
	m_scene.Spawn(terrain, glm::mat4(1.0f), instances);

	std::vector<GPUInstance> slots = m_renderer.SetScatter(std::move(scatter), uint32_t(instances.size()));
	instances.insert(instances.end(), slots.begin(), slots.end());
}


void App::mainLoop()
{
	auto previousTime = std::chrono::steady_clock::now();
	float fpsAccumulator = 0.0f; // seconds since the last title update
	uint32_t frameCount = 0;

	while (!glfwWindowShouldClose(m_window))
	{
		// frame delta time
		auto currentTime = std::chrono::steady_clock::now();
		float deltaTime = std::chrono::duration<float>(currentTime - previousTime).count();
		previousTime = currentTime;

		// fps accumulation
		fpsAccumulator += deltaTime;
		++frameCount;
		if (fpsAccumulator >= 1.0f)
		{
			char title[64];
			std::snprintf(title, sizeof(title), "UncleEngine - %.1f FPS (%.2f ms)",
				frameCount / fpsAccumulator, 1000.0f * fpsAccumulator / frameCount);
			glfwSetWindowTitle(m_window, title);
			fpsAccumulator = 0.0f;
			frameCount = 0;
		}

		glfwPollEvents();
		m_camera.processInput(m_window, deltaTime);

		m_renderer.Update(&m_camera, deltaTime);
		m_renderer.Render();

		if (glfwGetKey(m_window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
		{
			glfwSetWindowShouldClose(m_window, 1);
		}
	}
}