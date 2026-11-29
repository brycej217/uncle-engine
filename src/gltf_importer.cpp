#include "gltf_importer.h"
#include "utils.h"

#include <iostream>

ImportedModel GLTFImporter::Import(const std::string& path)
{
    tinygltf::Model model = Parse(path);

    ImportedModel importedModel{};
    
    int sceneIndex = model.defaultScene >= 0 ? model.defaultScene : 0;
    const tinygltf::Scene& scene = model.scenes[sceneIndex];

    for (int root : scene.nodes)
    {
        Walk(model, root, glm::mat4x4{ 1.0f }, importedModel);
    }

    return importedModel;
}

// uses tiny gltf library to parse and returns a model
tinygltf::Model GLTFImporter::Parse(const std::string& path)
{
    // declare gltf objects that will load and represent model of sceen
    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    std::string err, warn;

    // find out if gltf file uses binary data
    bool binary = false;
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("Failed to open glTF file: " + path);
        }
        uint32_t magic = 0;
        file.read(reinterpret_cast<char*>(&magic), sizeof(magic));
        binary = file.gcount() == 4 && magic == 0x46546C67u; // "glTF" little-endian
    }

    // attempt to load gltf/glb from file and catch warnings and errors
    bool res = binary ? loader.LoadBinaryFromFile(&model, &err, &warn, path)
        : loader.LoadASCIIFromFile(&model, &err, &warn, path);

    if (!warn.empty()) std::cout << "glTF warning: " << warn << std::endl;
    if (!err.empty())  std::cout << "glTF error: " << err << std::endl;
    if (!res) throw std::runtime_error("Failed to load glTF model: " + path);

    return model;
}

// populates imported model by walking node and extracting gltf data
void GLTFImporter::Walk(tinygltf::Model& model, int nodeIndex, const glm::mat4x4& parent, ImportedModel& out)
{
    // get local transform
    const auto& node = model.nodes[nodeIndex];
    glm::mat4x4 local = parent * gltfToGLM(node);

    // extract mesh data if it exists
    if (node.mesh >= 0)
    {
        const auto& mesh = model.meshes[node.mesh];
        for (int p = 0; p < (int)mesh.primitives.size(); ++p)
        {
            const auto& primitive = mesh.primitives[p];
            ImportedMesh importedMesh = ExtractMesh(model, primitive);
            ImportedMaterial importedMaterial = ExtractMaterial(model, primitive, out);

            // define part
            ImportedPart importedPart{};
            importedPart.local = local;
            importedPart.mesh = static_cast<uint32_t>(out.meshes.size());
            importedPart.material = static_cast<uint32_t>(out.materials.size());

            out.meshes.push_back(importedMesh);
            out.materials.push_back(importedMaterial);
            out.parts.push_back(importedPart);
        }
    }

    // keep walking through scene graph
    if (!node.children.empty())
    {
        for (auto& child : node.children)
        {
            Walk(model, child, local, out);
        }
    }
}

ImportedMesh GLTFImporter::ExtractMesh(const tinygltf::Model& model, const tinygltf::Primitive& primitive)
{
    ImportedMesh importedMesh{};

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

        importedMesh.vertices.push_back(vertex); // add vertex to mesh list
    }

    // now retrieve index data and add vertex offset before adding to index list
    const unsigned char* indexData = &indexBuffer.data[indexBufferView.byteOffset + indexAccessor.byteOffset];
    size_t indexCount = indexAccessor.count;
    importedMesh.indices.reserve(indexCount);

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
        importedMesh.indices.push_back(index);
    }

    return importedMesh;
}

ImportedMaterial GLTFImporter::ExtractMaterial(const tinygltf::Model& model, const tinygltf::Primitive& primitive, ImportedModel& out)
{
    ImportedMaterial importedMaterial{};

    // retrieve primitive's materials 
    if (primitive.material < 0 || primitive.material >= static_cast<int>(model.materials.size())) return {};

    // retrieve all textures from material
    const tinygltf::Material& material = model.materials[primitive.material];

    int textureIndex = material.pbrMetallicRoughness.baseColorTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
        const tinygltf::Texture& texture = model.textures[textureIndex];
        ImportedTexture diffuseTexture = ExtractTexture(model, texture, TextureType::DIFFUSE);

        importedMaterial.diffuseTexture = static_cast<uint32_t>(out.textures.size());
        out.textures.push_back(diffuseTexture);
    }

    textureIndex = material.normalTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
        const tinygltf::Texture& texture = model.textures[textureIndex];
        ImportedTexture normalTexture = ExtractTexture(model, texture, TextureType::NORMAL);

        importedMaterial.normalTexture = static_cast<uint32_t>(out.textures.size());
        out.textures.push_back(normalTexture);
    }

    textureIndex = material.pbrMetallicRoughness.metallicRoughnessTexture.index;
    if (textureIndex >= 0 && textureIndex < static_cast<int>(model.textures.size()))
    {
        const tinygltf::Texture& texture = model.textures[textureIndex];
        ImportedTexture roughnessTexture = ExtractTexture(model, texture, TextureType::ROUGHNESS);

        importedMaterial.roughnessTexture = static_cast<uint32_t>(out.textures.size());
        out.textures.push_back(roughnessTexture);
    }

    return importedMaterial;
}

ImportedTexture GLTFImporter::ExtractTexture(const tinygltf::Model& model, const tinygltf::Texture& texture, TextureType type)
{
    if (texture.source < 0 || texture.source >= static_cast<int>(model.images.size())) return {};

    const tinygltf::Image& img = model.images[texture.source];
    if (img.image.empty() || img.width <= 0 || img.height <= 0) return {};

    ImportedTexture out{};
    out.type = type;
    out.texWidth = static_cast<uint32_t>(img.width);
    out.texHeight = static_cast<uint32_t>(img.height);

    const size_t pixelCount = size_t(img.width) * img.height;
    const int comps = img.component;
    const bool wide = img.bits == 16;

    if (comps == 4 && !wide)
    {
        out.pixels = img.image;
        return out;
    }

    // expand gray / gray+alpha / RGB / 16-bit to RGBA8
    auto src = [&](size_t px, int c) -> uint8_t
    {
        size_t i = px * comps + c;
        return wide ? img.image[i * 2 + 1] : img.image[i];
    };

    out.pixels.resize(pixelCount * 4);
    for (size_t px = 0; px < pixelCount; ++px)
    {
        uint8_t* d = &out.pixels[px * 4];
        if (comps <= 2) { d[0] = d[1] = d[2] = src(px, 0); d[3] = comps == 2 ? src(px, 1) : 255; }
        else { d[0] = src(px, 0); d[1] = src(px, 1); d[2] = src(px, 2); d[3] = comps == 4 ? src(px, 3) : 255; }
    }

    return out;
}
