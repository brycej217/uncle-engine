#include "scene.h"

#include <filesystem>
#include <unordered_map>
#include <iostream>

void Scene::Init(const Device* device, ResourceManager* resources)
{
    m_device = device;
    m_resources = resources;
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

    // attempt to load gltf/glb from file and catch warnings and errors
	bool res = loader.LoadBinaryFromFile(&model, &err, &warn, scenePath);
    if (!warn.empty())
    {
        std::cout << "glTF warning: " << warn << std::endl;
    }
    if (!err.empty())
    {
        std::cout << "glTF error: " << err << std::endl;
    }
    if (!res)
    {
        throw std::runtime_error("Failed to load glTF model");
    }

    std::vector<Vertex> globalVertices;
    std::vector<uint32_t> globalIndices;

    // parse through all top level meshes (construct mesh record for each mesh)
    m_records.reserve(model.meshes.size());
    for (const auto& mesh : model.meshes)
    {
        MeshRecord record{ .name = mesh.name.c_str() }; // declare new mesh record to be parsed (link const name)
        GetMeshData(model, mesh, record, globalVertices, globalIndices); // fill vertex and index vectors
        GetMaterialData(model, mesh, record); // fill image desc and data to be created later
        m_records.push_back(std::move(record));
    }

    // after parsing upload mesh data to resource manager
    CreateSceneResources(globalVertices, globalIndices);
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
            .textureIndex = record.textureIndex
        };
        drawItems.push_back(drawItem);
    }
    return drawItems;
}

// construct draw globals struct out of resource pointers and return them
const DrawGlobals Scene::GetDrawGlobals() const
{
    // populate textures field
    std::vector<ImageResource*> textures;
    textures.reserve(m_textures.size());
    for (const auto& texture : m_textures)
    {
        textures.push_back(texture.Get());
    }

    DrawGlobals drawGlobals
    {
        .indexBuffer = m_indexBuffer.Get(),
        .vertexBuffer = m_vertexBuffer.Get(),
        .textures = textures
    };

    return drawGlobals;
}

/*
* Parses through mesh primitives to retrieve attribute data and fills in corresponding mesh record members
*/
void Scene::GetMeshData(const tinygltf::Model& model, const tinygltf::Mesh& mesh, MeshRecord& record, std::vector<Vertex>& globalVertices, std::vector<uint32_t>& globalIndices)
{
    record.vertexOffset = globalVertices.size(); // first vertex corresponding to mesh within global buffer
    record.firstIndex = globalIndices.size(); // first index corresponding to mesh
    std::vector<Vertex> vertices; // vertices corresponding to this mesh
    std::vector<uint32_t> indices; // indices corresponding to this mesh

    // parse through mesh's primitives to fetch accessors which will fetch geometry data
    for (const auto& primitive : mesh.primitives)
    {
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
void Scene::GetMaterialData(const tinygltf::Model& model, const tinygltf::Mesh& mesh, MeshRecord& record)
{
    // materials are stored per primitive not per mesh so parse through
    for (const auto& primitive : mesh.primitives)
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
}

/*
* Uploads runtime scene data to resource manager
*/
void Scene::CreateSceneResources(const std::vector<Vertex>& globalVertices, const std::vector<uint32_t>& globalIndices)
{
    // create global vertex and index buffers by uploading globals to resource manager
    BufferDesc vertexBufferDesc
    {
        .size = sizeof(Vertex) * globalVertices.size(),
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .allocFlags = 0
    };
    m_vertexBuffer = m_resources->Upload<BufferResource>("vertex_buffer", vertexBufferDesc, globalVertices.data(), m_device);

    BufferDesc indexBufferDesc
    {
        .size = sizeof(uint32_t) * globalIndices.size(),
        .usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
        .allocFlags = 0
    };
    m_indexBuffer = m_resources->Upload<BufferResource>("index_buffer", indexBufferDesc, globalIndices.data(), m_device);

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
    m_textures.push_back(m_resources->Upload<ImageResource>("default_texture", pixelDesc, static_cast<void*>(&pixel), m_device));


    // create texture resources based on record descriptions
    for (const auto& record : m_records)
    {
        if (record.textureIndex == 0) continue; // skip invalid uploads
        m_textures.push_back(m_resources->Upload<ImageResource>(record.name, record.imageDesc, record.imageData, m_device));
    }
}