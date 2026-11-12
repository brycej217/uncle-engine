#include "loader.h"

#include <fstream>
#include <filesystem>
#include <unordered_map>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <stb_image.h>

void Loader::Init(const Device* device, ResourceManager* resources)
{
    m_device = device;
    m_resources = resources;
}

void Loader::Load(const std::string& scenePath)
{
    // declare gltf objects that will load and represent model of sceen
    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    std::string err, warn;

    // find out if gltf file uses binary data
    bool binary = false;
    {
        std::ifstream file(scenePath, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("Failed to open glTF file: " + scenePath);
        }
        uint32_t magic = 0;
        file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
        binary = file.gcount() == 4 && magic == 0x46546C67u; // "glTF" little-endian
    }

    // attempt to load gltf/glb from file and catch warnings and errors
    bool res = binary ? loader.LoadBinaryFromFile(&model, &err, &warn, scenePath)
        : loader.LoadASCIIFromFile(&model, &err, &warn, scenePath);

    if (!warn.empty()) std::cout << "glTF warning: " << warn << std::endl;
    if (!err.empty())  std::cout << "glTF error: " << err << std::endl;
    if (!res) throw std::runtime_error("Failed to load glTF model: " + scenePath);

    // extract scene resources from model (mesh data (geometry, materials/texture), lights)
    std::vector<MeshData> meshDatas = LoadMeshes(model);
    std::vector<LightData> lightDatas = LoadLights(model);

    // utilize extract CPU data to create GPU resources
    CreateSceneResources(meshDatas, lightDatas);
}

/*
* Loads all mesh data from glTF model and returns vector containing them
* Note: glTF meshes are separated into individual smaller "primitives"
* Transform information is extracted per encapsulating "mesh" and then populated for each "primitive" (vertices, indices, material/texture) data struct
*/
std::vector<MeshData> Loader::LoadMeshes(const tinygltf::Model& model)
{
    std::vector<MeshData> meshDatas;

    for (size_t meshIndex = 0; meshIndex < model.meshes.size(); ++meshIndex)
    {
        const tinygltf::Mesh& mesh = model.meshes[meshIndex];
        glm::mat4x4 transform = GetNodeTransform(model, meshIndex, &tinygltf::Node::mesh); // per "mesh" transform provided to each "primitive"

        // extract MeshData for each individual primitive (vertices, indices, material/texture)
        for (size_t primitiveIndex = 0; primitiveIndex < mesh.primitives.size(); ++primitiveIndex)
        {
            MeshData meshData = LoadMesh(model, mesh, primitiveIndex);
            meshData.transform = transform; // update mesh data to have "mesh" transform
            meshDatas.push_back(std::move(meshData)); // push back to mesh data vector
        }
    }

    // terrain stuff
    MeshData terrain{ .name = "unk_terrain" };
   
    float size = 1000.0f;
    uint32_t resolution = 2000; // quads per side
    float triangleSize = size / resolution; // size of each triangle side
    uint32_t verticesPerSide = resolution + 1; // need additional vertex to create grid

    const glm::vec3 n{ 0.0f, 1.0f, 0.0f };
    const glm::vec4 t{ 1.0f, 0.0f, 0.0f, -1.0f };

    terrain.vertices.reserve(verticesPerSide * verticesPerSide);
    terrain.indices.reserve(resolution * resolution * 6);

    const float noiseScale = 0.02f;
    const float amplitude = 40.0f;
    float uvWorldSize = 15.0f;

    auto height = [&](float hx, float hz) { return fbm(hx * noiseScale, hz * noiseScale) * amplitude; };

    // create vertices
    for (uint32_t x = 0; x < verticesPerSide; ++x)
    {
        for (uint32_t z = 0; z < verticesPerSide; ++z)
        {
            float px = x * triangleSize;
            float pz = z * triangleSize;

            float dx = height(px + triangleSize, pz) - height(px - triangleSize, pz);
            float dz = height(px, pz + triangleSize) - height(px, pz - triangleSize);

            glm::vec3 normal = glm::normalize(glm::vec3(-dx, 2.0f * triangleSize, -dz));
            glm::vec4 tangent = glm::vec4(glm::normalize(glm::vec3(2.0f * triangleSize, dx, 0.0f)), -1.0f);

            terrain.vertices.push_back({
                .position = { px, height(px, pz), pz },
                .normal = normal,
                .tangent = tangent,
                .uv = { px / uvWorldSize, pz / uvWorldSize },
                });
        }
    }

    // create indices
    for (uint32_t x = 0; x < resolution; ++x)
    {
        for (uint32_t z = 0; z < resolution; ++z)
        {
            uint32_t i0 = x * verticesPerSide + z;
            uint32_t i1 = i0 + verticesPerSide;
            uint32_t i2 = i0 + 1;
            uint32_t i3 = i1 + 1;

            terrain.indices.insert(terrain.indices.end(), {
                i0, i2, i1,
                i1, i2, i3
            });
        }
    }

    terrain.transform = glm::translate(glm::mat4(1.0f), glm::vec3(-size * 0.5f, 0.0f, -size * 0.5f));

    // texturing
    auto loadTerrainTexture = [&](const char* path, TextureType type)
    {
            int width, height, channels;
            stbi_uc* pixels = stbi_load(path, &width, &height, &channels, STBI_rgb_alpha);

            if (!pixels)
            {
                std::cerr << "Failed to load terrain texture" << std::endl;
                return;
            }

            if (type == TextureType::ROUGHNESS)
            {
                for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i)
                    pixels[i * 4 + 2] = 0;
            }

            TextureData textureData{};
            textureData.type = type;
            textureData.image = pixels;
            textureData.texWidth = static_cast<uint32_t>(width);
            textureData.texHeight = static_cast<uint32_t>(height);
            textureData.texSize = static_cast<uint32_t>(width * height * 4);
            terrain.textures.push_back(std::move(textureData));
    };

    loadTerrainTexture("C:/Users/bryce/OneDrive/Desktop/Assets/terrain_sand.jpg", TextureType::DIFFUSE);
    loadTerrainTexture("C:/Users/bryce/OneDrive/Desktop/Assets/terrain_rough.jpg", TextureType::ROUGHNESS);

    meshDatas.push_back(terrain);

    return std::move(meshDatas);
}

namespace
{
    glm::vec2 randomGradient2(glm::vec2 p)
    {
        // hash p into pseudorandom angle
        p += 0.02f;
        float x = glm::dot(p, glm::vec2(123.4f, 234.5f));
        float y = glm::dot(p, glm::vec2(234.5f, 345.6f));
        glm::vec2 grad = glm::sin(glm::vec2(x, y)) * 43758.5453f;
        return glm::normalize(glm::sin(grad));
    }

    // easing function used by improved perlin noise
    float ease(float t)
    {
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }
}

float Loader::fbm(float x, float z, int octaves, float lacunarity, float gain)
{
    float sum = 0.0f;
    float amplitude = 1.0f;
    float frequency = 1.0f;
    float amplitudeSum = 0.0f;

    for (int i = 0; i < octaves; ++i)
    {
        glm::vec2 offset = glm::vec2(17.3f, 31.7f) * static_cast<float>(i);

        sum += perlin(x * frequency + offset.x, z * frequency + offset.y) * amplitude;
        amplitudeSum += amplitude;

        frequency *= lacunarity;
        amplitude *= gain;
    }

    return sum / amplitudeSum;
}

float Loader::perlin(float x, float z)
{
    // get local position in unit cube
    glm::vec2 pi{ std::floor(x), std::floor(z) };
    glm::vec2 pf = glm::vec2(x, z) - pi;

    // get corner positions
    glm::vec2 c00 = pi;
    glm::vec2 c10 = pi + glm::vec2(1.0f, 0.0f);
    glm::vec2 c01 = pi + glm::vec2(0.0f, 1.0f);
    glm::vec2 c11 = pi + glm::vec2(1.0f, 1.0f);

    // calculate dot products
    float d00 = glm::dot(randomGradient2(c00), pf - glm::vec2(0.0f, 0.0f));
    float d10 = glm::dot(randomGradient2(c10), pf - glm::vec2(1.0f, 0.0f));
    float d01 = glm::dot(randomGradient2(c01), pf - glm::vec2(0.0f, 1.0f));
    float d11 = glm::dot(randomGradient2(c11), pf - glm::vec2(1.0f, 1.0f));

    glm::vec2 f{ ease(pf.x), ease(pf.y) };

    float x0 = glm::mix(d00, d10, f.x);
    float x1 = glm::mix(d01, d11, f.x);

    return glm::mix(x0, x1, f.y);
}


std::vector<LightData> Loader::LoadLights(const tinygltf::Model& model)
{
    std::vector<LightData> lightDatas;
    for (size_t lightIndex = 0; lightIndex < model.lights.size(); ++lightIndex)
    {
        const tinygltf::Light& light = model.lights[lightIndex];
        glm::mat4x4 transform = GetNodeTransform(model, static_cast<int>(lightIndex), &tinygltf::Node::light);
        LightData lightData{ transform };
        lightDatas.push_back(lightData);
    }
    return std::move(lightDatas);
}

/// MESH LOADING FUNCTIONS

/*
* Extracts CPU Mesh Data for each primitive within glTF mesh and returns it
*/
MeshData Loader::LoadMesh(const tinygltf::Model& model, const tinygltf::Mesh& mesh, const int primitiveIndex)
{
    MeshData meshData{ .name = mesh.name + std::to_string(primitiveIndex) };

    const auto& primitive = mesh.primitives[primitiveIndex];
    GetMeshGeometry(model, primitive, meshData.vertices, meshData.indices);
    GetMeshMaterial(model, primitive, meshData.textures);
    return meshData;
}

/*
* Extracts "primitives" geometry data (vertices, indices)
*/
void Loader::GetMeshGeometry(const tinygltf::Model& model, const tinygltf::Primitive& primitive, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices)
{
    // query global accessors list with primitive's corresponding indices to get pointer to actual data
    const tinygltf::Accessor& indexAccessor = model.accessors[primitive.indices];
    const tinygltf::BufferView& indexBufferView = model.bufferViews[indexAccessor.bufferView];
    const tinygltf::Buffer& indexBuffer = model.buffers[indexBufferView.buffer];

    // query vertex attributes using primitive attribute pointers if they exist (buffer, bufferView, accessor)
    std::unordered_map<std::string, AttributeData> attributeMap;
    for (auto& attribute : kAttributes) // attribute list declared as member (POSITION, NORMAL, TANGENT, UV, COLOR)
    {
        AttributeData accessorList{};
        // if attribute not found set attribute map value to nullptr and continue
        if (primitive.attributes.find(attribute) == primitive.attributes.end())
        {
            attributeMap[attribute] = accessorList;
            continue;
        }

        // otherwise store pointer to buffer data in map
        accessorList.accessor = &model.accessors[primitive.attributes.at(attribute)];
        accessorList.bufferView = &model.bufferViews[accessorList.accessor->bufferView];
        accessorList.buffer = &model.buffers[accessorList.bufferView->buffer];
        attributeMap[attribute] = accessorList;
    }

    // loop through all vertex data and add to mesh list
    for (size_t i = 0; i < attributeMap["POSITION"].accessor->count; ++i)
    {
        Vertex vertex{};

        // extract position data
        AttributeData& positionData = attributeMap["POSITION"];
        if (!positionData.empty()) std::memcpy(&vertex.position, positionData.at(i), sizeof(glm::vec3));

        // extract normal data
        AttributeData& normalData = attributeMap["NORMAL"];
        if (!normalData.empty()) std::memcpy(&vertex.normal, normalData.at(i), sizeof(glm::vec3));

        // extract tangent data
        AttributeData& tangentData = attributeMap["TANGENT"];
        if (!tangentData.empty()) std::memcpy(&vertex.tangent, tangentData.at(i), sizeof(glm::vec4));

        // extract uv data
        AttributeData& uvData = attributeMap["TEXCOORD_0"];
        if (!uvData.empty()) std::memcpy(&vertex.uv, uvData.at(i), sizeof(glm::vec2));

        // extract color data
        AttributeData& colorData = attributeMap["COLOR_0"];
        if (!colorData.empty()) std::memcpy(&vertex.color, colorData.at(i), sizeof(glm::vec3));

        vertices.push_back(vertex); // add vertex to mesh list
    }

    // now retrieve index data and add vertex offset before adding to index list
    const unsigned char* indexData = &indexBuffer.data[indexBufferView.byteOffset + indexAccessor.byteOffset];
    size_t indexCount = indexAccessor.count;
    indices.reserve(indices.size() + indexCount);

    for (size_t i = 0; i < indexCount; ++i)
    {
        uint32_t index = 0;
        if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
        {
            index = getIndex<uint16_t>(indexData, i);
        }
        else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
        {
            index = getIndex<uint32_t>(indexData, i);
        }
        else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE)
        {
            index = getIndex<uint8_t>(indexData, i);
        }
        indices.push_back(index);
    }
}

// issue: materials are stored per primitive will likely need a different structure to assign material indices to mesh record
void Loader::GetMeshMaterial(const tinygltf::Model& model, const tinygltf::Primitive& primitive, std::vector<TextureData>& textures)
{
    // retrieve primitive's materials 
    if (primitive.material < 0 || primitive.material >= static_cast<int>(model.materials.size())) return;

    // retrieve all textures from material
    const tinygltf::Material& material = model.materials[primitive.material];

    int textureIndex = material.pbrMetallicRoughness.baseColorTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
       
        // retrieve image (source) from texture
        const tinygltf::Texture& texture = model.textures[textureIndex];
        if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size())) return;

        TextureData textureData{};
        const auto* modelImage = &model.images[texture.source];
        textureData.type = TextureType::DIFFUSE;
        textureData.image = (void*)modelImage->image.data();
        textureData.texWidth = static_cast<uint32_t>(modelImage->width);
        textureData.texHeight = static_cast<uint32_t>(modelImage->height);
        textures.push_back(std::move(textureData));
    }

    textureIndex = material.normalTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
        // retrieve image (source) from texture
        const tinygltf::Texture& texture = model.textures[textureIndex];
        if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size())) return;

        TextureData textureData{};
        const auto* modelImage = &model.images[texture.source];
        textureData.type = TextureType::NORMAL;
        textureData.image = (void*)modelImage->image.data();
        textureData.texWidth = static_cast<uint32_t>(modelImage->width);
        textureData.texHeight = static_cast<uint32_t>(modelImage->height);
        textures.push_back(std::move(textureData));
    }

    textureIndex = material.pbrMetallicRoughness.metallicRoughnessTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
        // retrieve image (source) from texture
        const tinygltf::Texture& texture = model.textures[textureIndex];
        if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size())) return;

        TextureData textureData{};
        const auto* modelImage = &model.images[texture.source];
        textureData.type = TextureType::ROUGHNESS;
        textureData.image = (void*)modelImage->image.data();
        textureData.texWidth = static_cast<uint32_t>(modelImage->width);
        textureData.texHeight = static_cast<uint32_t>(modelImage->height);
        textures.push_back(std::move(textureData));
    }
}

/*
* Extracts transform data for (meshes, lights, camera) based on index and member selector
* Note: member selectors are offsets into structs that tell what field to look at
*/

/// NODE TRANSFORM EXTRACTION FUNCTIONS
glm::mat4x4 Loader::GetNodeTransform(const tinygltf::Model& model, const int index, int tinygltf::Node::* field)
{
    glm::mat4 meshTransform{ 1.0f };
    glm::mat4x4 identity{ 1.0f };
    for (const auto& node : model.nodes)
    {
        if (NodeRecurse(model, index, field, node, identity, meshTransform))
        {
            return meshTransform;
        }
    }
}

/*
* Recurses through nodes until field matches index of query
*/
bool Loader::NodeRecurse(const tinygltf::Model& model, const int index, int tinygltf::Node::* field, const tinygltf::Node& node,
    const glm::mat4x4& parentTransform, glm::mat4x4& transform)
{
    const glm::mat4x4 localTransform = parentTransform * nodeTransform(node);

    if (node.*field == index)
    {
        transform = localTransform;
        return true;
    }
    else if (!node.children.empty())
    {
        for (const auto& child : node.children)
        {
            if (NodeRecurse(model, index, field, model.nodes[child], localTransform, transform))
            {
                return true;
            }
        }
        return false;
    }
    return false;
}

/// GPU RESOURCE CREATION FUNCTIONS
/*
* Uploads runtime scene data to resource manager
*/
void Loader::CreateSceneResources(const std::vector<MeshData>& meshDatas, const std::vector<LightData>& lightDatas)
{
    for (auto& meshData : meshDatas)
    {
        m_meshes.push_back(m_resources->CreateResource<MeshResource>("mesh" + std::to_string(m_meshes.size()), meshData, m_device, m_resources)); // NOTE: "mesh" + m_meshes.size() is actually a pointer arithmetic bug that increase m_meshes
    }

    /*
    BufferDesc lightBufferDesc
    {
        .size = sizeof(Light) * globalLights.size(),
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .allocFlags = 0
    };
    m_lightBuffer = m_resources->CreateResource<BufferResource>("lights_buffer", transformBufferDesc, globalLights.data(), m_device);*/
}

// construct draw items out of mesh records and return them
const std::vector<DrawItem> Loader::GetDrawItems() const
{
    std::vector<DrawItem> drawItems;
    drawItems.reserve(m_meshes.size());
    for (const auto& mesh : m_meshes) // parse through records and create draw commands
    {
        drawItems.push_back(mesh.lock()->GetDrawItem());
    }
    return drawItems;
}

// construct draw globals struct out of resource pointers and return them
const DrawGlobals Loader::GetDrawGlobals() const
{
    DrawGlobals drawGlobals
    {
        .vertexBuffer = m_resources->GetVertexBuffer(),
        .indexBuffer = m_resources->GetIndexBuffer(),
        .transformBuffer = m_resources->GetTransformBuffer(),
        .textures = m_resources->GetTextures()
    };

    return drawGlobals;
}