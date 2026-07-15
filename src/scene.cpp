#include "scene.h"

#include <filesystem>
#include <iostream>

void Scene::Init(const Device* device, ResourceManager* resources)
{
    m_device = device;
    m_resources = resources;
}

/*
* Method which populates scene data as collection of mesh structs
*/
void Scene::ParseScene(const std::string& scenePath)
{
    // declare gltf loader and scene representation to be parsed
	tinygltf::Model model;
	tinygltf::TinyGLTF loader;
	std::string err, warn;

    // attempt to load glb file and catch warnings and errors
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

    // process all meshes
    std::vector<MeshDef> meshDefs;
    for (const auto& mesh : model.meshes)
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        for (const auto& primitive : mesh.primitives)
        {
            // get indices
            const tinygltf::Accessor& indexAccessor = model.accessors[primitive.indices];
            const tinygltf::BufferView& indexBufferView = model.bufferViews[indexAccessor.bufferView];
            const tinygltf::Buffer& indexBuffer = model.buffers[indexBufferView.buffer];
        
            // get positions
            const tinygltf::Accessor& posAccessor = model.accessors[primitive.attributes.at("POSITION")];
            const tinygltf::BufferView& posBufferView = model.bufferViews[posAccessor.bufferView];
            const tinygltf::Buffer& posBuffer = model.buffers[posBufferView.buffer];

            // get tex coords if available
            bool hasTexCoords = primitive.attributes.find("TEXCOORD_0") != primitive.attributes.end();
            const tinygltf::Accessor* texCoordAccessor = nullptr;
            const tinygltf::BufferView* texCoordBufferView = nullptr;
            const tinygltf::Buffer* texCoordBuffer = nullptr;

            if (hasTexCoords)
            {
                texCoordAccessor = &model.accessors[primitive.attributes.at("TEXCOORD_0")];
                texCoordBufferView = &model.bufferViews[texCoordAccessor->bufferView];
                texCoordBuffer = &model.buffers[texCoordBufferView->buffer];
            }

            uint32_t baseVertex = static_cast<uint32_t>(vertices.size());

            for (size_t i = 0; i < posAccessor.count; ++i)
            {
                Vertex vertex{};
                
                const float* pos = reinterpret_cast<const float*>(&posBuffer.data[posBufferView.byteOffset + posAccessor.byteOffset + i * 12]);
                vertex.position = { pos[0], -pos[1], pos[2] };

                if (hasTexCoords)
                {
                    const float* texCoord = reinterpret_cast<const float*>(&texCoordBuffer->data[texCoordBufferView->byteOffset + texCoordAccessor->byteOffset + i * 8]);
                    vertex.uv = { texCoord[0], texCoord[1] };
                }
                else
                {
                    vertex.uv = { 0.0f, 0.0f };
                }

                vertex.color = { 1.0f, 1.0f, 1.0f };
                vertices.push_back(vertex);
            }

            // get index data
            const unsigned char* indexData = &indexBuffer.data[indexBufferView.byteOffset + indexAccessor.byteOffset];
            size_t indexCount = indexAccessor.count;
            size_t indexStride = 0;

            if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
            {
                indexStride = sizeof(uint16_t);
            }
            else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
            {
                indexStride = sizeof(uint32_t);
            }
            else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE)
            {
                indexStride = sizeof(uint8_t);
            }
            else
            {
                throw std::runtime_error("Unsupported index component type");
            }

            indices.reserve(indices.size() + indexCount);

            for (size_t i = 0; i < indexCount; i++)
            {
                uint32_t index = 0;

                if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
                {
                    index = *reinterpret_cast<const uint16_t*>(indexData + i * indexStride);
                }
                else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
                {
                    index = *reinterpret_cast<const uint32_t*>(indexData + i * indexStride);
                }
                else if (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE)
                {
                    index = *reinterpret_cast<const uint8_t*>(indexData + i * indexStride);
                }

                indices.push_back(baseVertex + index);
            }
            // get texture information
            const auto* image = GetBaseColorImage(model, primitive);

            MeshDef meshDef
            {
                .name = mesh.name,
                .vertices = std::move(vertices),
                .indices = std::move(indices),
            };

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

                meshDef.imageDesc = imageDesc;
                meshDef.imageData = (void*)image->image.data();
                
            }

            meshDefs.push_back(std::move(meshDef));
        }
    }

    // upload mesh data to resource manager
    for (auto& meshDef : meshDefs)
    {
        auto meshHandle = m_resources->Upload<Mesh>(meshDef.name, meshDef.vertices, meshDef.indices, m_device);
        m_meshes.push_back(meshHandle);

        // if texture is found then load texture
        ResourceHandle<Texture> textureHandle;
        if (!meshDef.texturePath.empty())
        {
            textureHandle = m_resources->Load<Texture>(meshDef.texturePath);
        }
        else if (meshDef.imageData)
        {
            textureHandle = m_resources->Upload<Texture>(meshDef.name, meshDef.imageDesc, meshDef.imageData, m_device);
        }
        m_textures.push_back(textureHandle);
    }
}

const tinygltf::Image* Scene::GetBaseColorImage(const tinygltf::Model& model, const tinygltf::Primitive& primitive)
{
    if (primitive.material < 0 || primitive.material >= static_cast<int>(model.materials.size()))
    {
        return nullptr;
    }

    const tinygltf::Material& material = model.materials[primitive.material];
    const int textureIndex = material.pbrMetallicRoughness.baseColorTexture.index;

    if (textureIndex < 0 || textureIndex >= static_cast<int>(model.textures.size()))
    {
        return nullptr;
    }

    const tinygltf::Texture& texture = model.textures[textureIndex];

    if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size()))
    {
        return nullptr;
    }

    return &model.images[texture.source];
}
