#include "scene.h"

#include <fstream>
#include <filesystem>
#include <unordered_map>
#include <iostream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

void Scene::Init(const Device* device, ResourceManager* resources)
{
    m_device = device;
    m_resources = resources;
}

// construct draw items out of mesh records and return them
const std::vector<DrawItem> Scene::GetDrawItems() const
{
    std::vector<DrawItem> drawItems;
    drawItems.reserve(m_records.size());
    for (const auto& record : m_records) // parse through records and create draw commands
    {
        DrawItem drawItem
        {
            .indexCount = record.indexCount,
            .instanceCount = 1,
            .firstIndex = record.firstIndex,
            .vertexOffset = record.vertexOffset,
            .firstInstance = 0,
            .textureIndex = record.textureIndex,
            .transformIndex = record.transformIndex
        };
        drawItems.push_back(drawItem);
    }
    return drawItems;
}

// construct draw globals struct out of resource pointers and return them
const DrawGlobals Scene::GetDrawGlobals() const
{
    // populate textures field
    std::vector<std::weak_ptr<ImageResource>> textures;
    textures.reserve(m_textures.size());
    for (const auto& texture : m_textures)
    {
        textures.push_back(std::move(texture));
    }

    DrawGlobals drawGlobals
    {
        .vertexBuffer = std::move(m_vertexBuffer),
        .indexBuffer = std::move(m_indexBuffer),
        .transformBuffer = std::move(m_transformBuffer),
        .textures = std::move(textures)
    };

    return drawGlobals;
}

/*
* Method which populates scene data as collection of mesh structs
*/
void Scene::LoadGLTF(const std::string& scenePath)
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

    std::vector<Vertex> globalVertices;
    std::vector<uint32_t> globalIndices;
    std::vector<glm::mat4x4> globalTransforms;
    std::vector<Light> globalLights;

    // parse through all top level meshes (construct mesh record for each mesh)
    for (size_t meshIndex = 0; meshIndex < model.meshes.size(); ++meshIndex)
    {
        const tinygltf::Mesh& mesh = model.meshes[meshIndex];
        uint32_t transformIndex = GetTransformData(model, static_cast<int>(meshIndex), globalTransforms);

        for (size_t primitiveIndex = 0; primitiveIndex < mesh.primitives.size(); ++primitiveIndex)
        {
            MeshRecord record{ .name = mesh.name + std::to_string(primitiveIndex) };
            record.transformIndex = transformIndex;

            const auto& primitive = mesh.primitives[primitiveIndex];

            GetMeshData(model, primitive, record, globalVertices, globalIndices);
            GetMaterialData(model, primitive, record);
            m_records.push_back(std::move(record));
        }
    }

    for (size_t lightIndex = 0; lightIndex < model.lights.size(); ++lightIndex)
    {
        const tinygltf::Light& light = model.lights[lightIndex];
        uint32_t transformIndex = GetLightData(model, static_cast<int>(lightIndex), globalTransforms);
        Light lightRecord{ .transformIndex = transformIndex };
        globalLights.push_back(lightRecord);
    }

    // after parsing upload mesh data to resource manager
    CreateSceneResources(globalVertices, globalIndices, globalTransforms, globalLights);
}

// convert's gltf node's matrix attribute to a glm mat4x4
glm::mat4x4 Scene::matrixToGLM(const std::vector<double>& matrix)
{
    return glm::mat4x4 // gltf matrices are column-major order (columns are laid out flat in memory)
    { // glm takes column major though
        matrix[0], matrix[1], matrix[2], matrix[3],
        matrix[4], matrix[5], matrix[6], matrix[7],
        matrix[8], matrix[9], matrix[10], matrix[11],
        matrix[12], matrix[13], matrix[14], matrix[15]
    };
}

// convert's gltf node's trs matrices to a glm mat4x4
glm::mat4x4 Scene::TRSToGLM(const std::vector<double>& translation, const std::vector<double>& rotation, const std::vector<double>& scale)
{
    // transfomration order is always TRS
    glm::mat4x4 identity = glm::mat4x4(1.0f);
    glm::mat4x4 translateMat = glm::translate(identity, glm::vec3(translation[0], translation[1], translation[2]));

    // rotation (represented in gltf as quaternion)
    glm::quat quaternion{float(rotation[3]), float(rotation[0]), float(rotation[1]), float(rotation[2])}; // gltf rotations are quarternions
    glm::mat4x4 rotationMat = glm::mat4x4(quaternion); // convert from quaternion to mat4x4
    
    // scale
    glm::mat4x4 scaleMat = glm::scale(identity, glm::vec3(scale[0], scale[1], scale[2]));
    return translateMat * rotationMat * scaleMat;
}

glm::mat4x4 Scene::nodeTransform(const tinygltf::Node& node)
{
    if (node.matrix.size() == 16) return matrixToGLM(node.matrix);

    glm::mat4 T(1.0f), R(1.0f), S(1.0f);
    if (node.translation.size() == 3)
        T = glm::translate(glm::mat4(1.0f),
            glm::vec3(node.translation[0], node.translation[1], node.translation[2]));
    if (node.rotation.size() == 4)
        R = glm::mat4_cast(glm::quat(float(node.rotation[3]),
            float(node.rotation[0]), float(node.rotation[1]), float(node.rotation[2])));
    if (node.scale.size() == 3)
        S = glm::scale(glm::mat4(1.0f),
            glm::vec3(node.scale[0], node.scale[1], node.scale[2]));
    return T * R * S;
}


bool Scene::Recurse(const tinygltf::Model& model, int meshIndex, const tinygltf::Node& node,
    const glm::mat4x4& parentTransform, glm::mat4x4& meshTransform)
{
    const glm::mat4 localTransform = parentTransform * nodeTransform(node);

    if (node.mesh == meshIndex) // if name matches return transform
    {
        meshTransform = localTransform;
        return true;
    }
    else if (!node.children.empty())
    {
        for (const auto& child : node.children)
        {
            if (Recurse(model, meshIndex, model.nodes[child], localTransform, meshTransform))
            {
                return true;
            }
        }
        return false;
    }
    return false;
}

bool Scene::RecurseLight(const tinygltf::Model& model, int lightIndex, const tinygltf::Node& node,
    const glm::mat4x4& parentTransform, glm::mat4x4& lightTransform)
{
    const glm::mat4 localTransform = parentTransform * nodeTransform(node);

    if (node.light == lightIndex) // if name matches return transform
    {
        lightTransform = localTransform;
        return true;
    }
    else if (!node.children.empty())
    {
        for (const auto& child : node.children)
        {
            if (RecurseLight(model, lightIndex, model.nodes[child], localTransform, lightTransform))
            {
                return true;
            }
        }
        return false;
    }
    return false;
}

// naive parse through all nodes for each mesh TODO: optimize to cache nodes
uint32_t Scene::GetTransformData(const tinygltf::Model& model, int meshIndex,std::vector<glm::mat4x4>& globalTransforms)
{
    glm::mat4 meshTransform{1.0f};
    glm::mat4x4 identity{ 1.0f };
    for (const auto& node : model.nodes)
    {
        if (Recurse(model, meshIndex, node, identity, meshTransform))
        {
            // transform found: store transform, update mesh record, and return early
            globalTransforms.push_back(meshTransform);
            return globalTransforms.size() - 1;
        }
    }
}

uint32_t Scene::GetLightData(const tinygltf::Model& model, int lightIndex, std::vector<glm::mat4x4>& globalTransforms)
{
    glm::mat4 lightTransform{ 1.0f };
    glm::mat4x4 identity{ 1.0f };
    for (const auto& node : model.nodes)
    {
        if (RecurseLight(model, lightIndex, node, identity, lightTransform))
        {
            // transform found: store transform, update mesh record, and return early
            globalTransforms.push_back(lightTransform);
            return globalTransforms.size() - 1;
        }
    }
}
/*
* Parses through mesh primitives to retrieve attribute data and fills in corresponding mesh record members
*/
void Scene::GetMeshData(const tinygltf::Model& model, const tinygltf::Primitive& primitive, MeshRecord& record, std::vector<Vertex>& globalVertices, std::vector<uint32_t>& globalIndices)
{
    record.vertexOffset = globalVertices.size(); // first vertex corresponding to mesh within global buffer
    record.firstIndex = globalIndices.size(); // first index corresponding to mesh
    std::vector<Vertex> vertices; // vertices corresponding to this mesh
    std::vector<uint32_t> indices; // indices corresponding to this mesh

    // query global accessors list with primitive's corresponding indices to get pointer to actual data
    const tinygltf::Accessor& indexAccessor = model.accessors[primitive.indices];
    const tinygltf::BufferView& indexBufferView = model.bufferViews[indexAccessor.bufferView];
    const tinygltf::Buffer& indexBuffer = model.buffers[indexBufferView.buffer];

    // query vertex attributes using primitive attribute pointers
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

    // note vertex offset which will be added to index data to offset within this mesh's vertex buffer
    uint32_t vertexOffset = static_cast<uint32_t>(vertices.size());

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
        if (!tangentData.empty()) std::memcpy(&vertex.tangent, tangentData.at(i), sizeof(glm::vec3));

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
        indices.push_back(vertexOffset + index); // increment index by vertex offset so it can point properly within mesh buffer
    }

    // mesh has completed processing add vectors to global buffers
    globalVertices.insert(globalVertices.end(), vertices.begin(), vertices.end());
    globalIndices.insert(globalIndices.end(), indices.begin(), indices.end());
    
    record.indexCount = static_cast<uint32_t>(globalIndices.size() - record.firstIndex); // obtain number of vertices corresponding to mesh (TODO: understand)

    // store vectors in mesh record
    record.vertices = std::move(vertices);
    record.indices = std::move(indices);
}

// issue: materials are stored per primitive will likely need a different structure to assign material indices to mesh record
void Scene::GetMaterialData(const tinygltf::Model& model, const tinygltf::Primitive& primitive, MeshRecord& record)
{
    // retrieve primitive's materials 
    if (primitive.material < 0 || primitive.material >= static_cast<int>(model.materials.size()))
    {
        record.textureIndex = 0;
        return;
    }

    // retrieve texture from material
    const tinygltf::Material& material = model.materials[primitive.material];
    const int textureIndex = material.pbrMetallicRoughness.baseColorTexture.index;

    if (textureIndex < 0 || textureIndex >= static_cast<int>(model.textures.size()))
    {
        record.textureIndex = 0;
        return;
    }

    // retrieve image (source) from texture
    const tinygltf::Texture& texture = model.textures[textureIndex];
    if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size()))
    {
        record.textureIndex = 0;
        return;
    }
    const auto* image = &model.images[texture.source];

    // image has been retrieved generate image description and store image data to be uploaded to resource manager later
    if (image)
    {
        ImageDesc imageDesc
        {
            .size = static_cast<VkDeviceSize>(image->image.size()),
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT,
            .allocFlags = 0,
            .format = VK_FORMAT_R8G8B8A8_SRGB,
            .layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
            .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
            .width = static_cast<uint32_t>(image->width),
            .height = static_cast<uint32_t>(image->height),
        };

        record.imageDesc = imageDesc;
        record.imageData = (void*)image->image.data();
        record.textureIndex = ++m_numTextures;
    }
    else
    {
        record.textureIndex = 0;
    }
}

/*
* Uploads runtime scene data to resource manager
*/
void Scene::CreateSceneResources(const std::vector<Vertex>& globalVertices, const std::vector<uint32_t>& globalIndices, const std::vector<glm::mat4x4>& globalTransforms, const std::vector<Light>& globalLights)
{
    // create global vertex and index buffers by uploading globals to resource manager
    BufferDesc vertexBufferDesc
    {
        .size = sizeof(Vertex) * globalVertices.size(),
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .allocFlags = 0
    };
    m_vertexBuffer = m_resources->CreateResource<BufferResource>("vertex_buffer", vertexBufferDesc, globalVertices.data(), m_device);

    BufferDesc indexBufferDesc
    {
        .size = sizeof(uint32_t) * globalIndices.size(),
        .usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        .allocFlags = 0
    };
    m_indexBuffer = m_resources->CreateResource<BufferResource>("index_buffer", indexBufferDesc, globalIndices.data(), m_device);

    BufferDesc transformBufferDesc
    {
        .size = sizeof(glm::mat4x4) * globalTransforms.size(),
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .allocFlags = 0
    };
    m_transformBuffer = m_resources->CreateResource<BufferResource>("transform_buffer", transformBufferDesc, globalTransforms.data(), m_device);

    BufferDesc lightBufferDesc
    {
        .size = sizeof(Light) * globalLights.size(),
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .allocFlags = 0
    };
    m_lightBuffer = m_resources->CreateResource<BufferResource>("lights_buffer", transformBufferDesc, globalLights.data(), m_device);


    // create default texture (white pixel)
    uint32_t pixel = 0xFFFFFFFF;
    ImageDesc pixelDesc
    {
        .size = sizeof(pixel),
        .usage = VK_IMAGE_USAGE_SAMPLED_BIT,
        .allocFlags = 0,
        .format = VK_FORMAT_R8G8B8A8_SRGB,
        .layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
        .aspect = VK_IMAGE_ASPECT_COLOR_BIT,
        .width = 1,
        .height = 1,
    };
    m_textures.push_back(m_resources->CreateResource<ImageResource>("default_texture", pixelDesc, static_cast<void*>(&pixel), m_device));


    // create texture resources based on record descriptions
    for (const auto& record : m_records)
    {
        if (record.textureIndex == 0) continue; // skip invalid uploads
        m_textures.push_back(m_resources->CreateResource<ImageResource>(record.name, record.imageDesc, record.imageData, m_device));
    }
}