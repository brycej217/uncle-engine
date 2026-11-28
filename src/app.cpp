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
	Handle<Model> terrain = m_assets.Register("terrain", terrain::BuildModel(), false);

	Handle<GPUMesh> terrainMesh{ m_assets.Get(terrain)->parts[0].mesh };
	Handle<GPUMaterial> terrainMaterial{ m_assets.Get(terrain)->parts[0].material };
	{
		using namespace terrain;
		const glm::vec3 halfExtent{ kSize * 0.5f, kAmplitude * 0.5f, kSize * 0.5f };
		m_assets.SetMeshBounds(terrainMesh, halfExtent, glm::length(halfExtent) * 1.05f);
	}
	m_assets.SetMaterialFlag(terrainMaterial, MATERIAL_TERRAIN);

	// place scattered assets
	std::vector<ScatterAsset> scatter;
	scatterAssets(scatter);

	// scatter local assets
	std::vector<ScatterAsset> local;
	scatterLocalAssets(local);

	// environment mapping
	Handle<GPUTexture> env = m_assets.LoadEnvironment("C:/Users/bryce/OneDrive/Desktop/Assets/sky.hdr");
	m_renderer.SetEnvironment(env.index, float(m_assets.EnvironmentMapMipLevels() - 1));

	// terrain material loading
	const std::string root = "C:/Users/bryce/OneDrive/Desktop/Assets/terrain/";
	TerrainLayer sand  = m_assets.LoadTerrainLayer(root + "sandy_gravel_4k.gltf",      4.0f);
	TerrainLayer grass = m_assets.LoadTerrainLayer(root + "rocky_terrain_02_4k.gltf", 3.0f);
	TerrainLayer rock  = m_assets.LoadTerrainLayer(root + "dark_rock_02_4k.gltf",   8.0f);
	TerrainLayer snow  = m_assets.LoadTerrainLayer(root + "snow_02_4k.gltf",           6.0f);

	// order: SAND, GRASS, DIRT, ROCK, SNOW
	TerrainMaterial terrainLayers{ { sand, grass, sand, rock, snow } };
	m_assets.SetTerrainMaterial(terrainLayers);

	// create gpu tables and textures
	m_assets.CreateGPUBuffers();
	m_renderer.CreateDescriptorSets(m_assets.GetItems<GPUTexture>());

	// create terrain by modifying terrain mesh in compute
	m_renderer.GenerateTerrain(Handle<GPUMesh>{ m_assets.Get(terrain)->parts[0].mesh });
	m_scene.Spawn(terrain, glm::mat4(1.0f), instances); // place in word by appending to instance buffer

	// create scattered instance buffer in compute and append to instances
	std::vector <GPUInstance> placed = m_renderer.PlaceAssets(scatter);
	instances.insert(instances.end(), placed.begin(), placed.end());

	// append local slots to instance buffer
	std::vector<GPUInstance> localSlots = m_renderer.SetLocalScatter(local, 1000.0f, uint32_t(instances.size()));
	instances.insert(instances.end(), localSlots.begin(), localSlots.end());

	// create gpu visible instane buffer for rendering
	m_assets.CreateGPUInstanceBuffer(instances);
	m_renderer.CreateDrawBuffers(instances);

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
		m_renderer.Render();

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

void App::scatterAssets(std::vector<ScatterAsset>& scatter)
{
	Handle<Model> rocks = m_assets.Load("C:/Users/bryce/OneDrive/Desktop/Assets/rock.glb");
	ScatterAsset rocksRule
	{
		.slopeBand = { 0.10f, 0.20f, 0.70f, 0.85f },
		.heightBand = { -1.0f, -1.0f, 2.0f, 2.0f },
		.spacing = 15.0f,
		.density = 0.3f,
		.scaleMin = 3.0f,
		.scaleMax = 8.0f,
		.alignToNormal = 0.8f, // mostly follows the slope
		.sink = 0.25f,
		.seed = 11,
	};
	//m_scene.AddScatter(rocks, rocksRule, scatter);

	Handle<Model> tree = m_assets.Load("C:/Users/bryce/OneDrive/Desktop/Assets/tree_small_02_4k/tree_small_02_4k.gltf");
	ScatterAsset treeRule
	{
		.slopeBand = { -1.0f, -1.0f, 0.06f, 0.13f }, // full up to 20, gone by 30
		.heightBand = { -1.0f, -1.0f, 0.55f, 0.70f }, // thin out from halfway up
		.spacing = 15.0f,
		.density = 0.02f,
		.scaleMin = 12.0f,
		.scaleMax = 30.0f,
		.alignToNormal = 0.0f, // trees grow straight up
		.sink = 0.05f, // just enough that the trunk doesn't float on slopes
		.seed = 22,
	};
	m_scene.AddScatter(tree, treeRule, scatter);

	Handle<Model> trunk = m_assets.Load("C:/Users/bryce/OneDrive/Desktop/Assets/dead_tree_trunk_4k/dead_tree_trunk_4k.gltf");
	ScatterAsset trunkRule
	{
		.slopeBand = { -1.0f, -1.0f, 0.06f, 0.13f }, // full up to 20, gone by 30
		.heightBand = { -1.0f, -1.0f, 0.55f, 0.70f },
		.spacing = 15.0f,
		.density = 0.03f,
		.scaleMin = 5.0f,
		.scaleMax = 18.0f,
		.alignToNormal = 0.5f, // mostly follows the slope
		.sink = 0.05f,
		.seed = 33,
	};
	m_scene.AddScatter(trunk, trunkRule, scatter);
}

void App::scatterLocalAssets(std::vector<ScatterAsset>& local)
{
	//Handle<Model> pebbles = m_assets.Load("C:/Users/bryce/OneDrive/Desktop/Assets/pebbles.glb");
	//ScatterAsset pebbleRule
	//{
	//	.slopeBand = { -1.0f, -1.0f, 0.50f, 0.70f },  // anywhere but cliffs
	//	.heightBand = { -1.0f, -1.0f, 2.0f, 2.0f },
	//	.spacing = 0.8f,
	//	.density = 0.5f,
	//	.scaleMin = 0.5f,                         // depends on the mesh's own size
	//	.scaleMax = 1.5f,
	//	.alignToNormal = 1.0f,                         // lie flat on the ground
	//	.sink = 0.2f,
	//	.seed = 101,
	//};
	//m_scene.AddScatter(pebbles, pebbleRule, local);

	Handle<Model> grass = m_assets.Load("C:/Users/bryce/OneDrive/Desktop/Assets/terrain_local/grass1.glb");
	ScatterAsset grassRule
	{
		.slopeBand = { -1.0f, -1.0f, 0.15f, 0.25f },  // gentle slopes only
		.heightBand = { -1.0f, -1.0f, 0.35f, 0.45f },  // roughly where the grass texture layer is
		.spacing = 3.6f,
		.density = 0.2f,
		.scaleMin = 1.8f,
		.scaleMax = 3.8f,
		.alignToNormal = 0.3f,
		.sink = 0.05f,
		.seed = 202,
	};
	m_scene.AddScatter(grass, grassRule, local);
}
