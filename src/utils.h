#pragma once

#include <fstream>
#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <tiny_gltf.h>
#include <stb_image.h>
#include <glm/gtc/packing.hpp>
#include "structs.h"

/*
* Debug print function utilized by debug messenger
*/
#ifndef NDEBUG
#define DBG_PRINT(...)                      \
    do                                      \
    {                                       \
        fprintf(stderr, __VA_ARGS__);       \
    } while (0)
#else
#define DBG_PRINT(...) do { } while (0)
#endif

/*
* Vulkan success check macro that checks if result is success otherwise prints debug message.
* Variadic parameter allows for string formatting/more data to be passed (%d, etc.)
* Note: ## ensures that trailing comma is eaten if no VA_ARGS are passed
*/
#define VK_CHECK(_res, _msg, ...)                                      \
    do {                                                               \
        VkResult vkRes = _res;                                         \
        if (vkRes != VK_SUCCESS) {                                     \
            fprintf(stderr, "[VkResult: %d] " _msg "\n",               \
                    vkRes, ##__VA_ARGS__);                             \
            abort();                                                   \
        }                                                              \
    } while (0)

// MATRIX CONVERSION FUNCTIONS
// convert's gltf node's matrix attribute to a glm mat4x4
inline glm::mat4x4 matrixToGLM(const std::vector<double>&matrix)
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
inline glm::mat4x4 TRSToGLM(const std::vector<double>&translation, const std::vector<double>&rotation, const std::vector<double>&scale)
{
    // transfomration order is always TRS
    glm::mat4x4 identity = glm::mat4x4(1.0f);
    glm::mat4x4 translateMat = glm::translate(identity, glm::vec3(translation[0], translation[1], translation[2]));

    // rotation (represented in gltf as quaternion)
    glm::quat quaternion{ float(rotation[3]), float(rotation[0]), float(rotation[1]), float(rotation[2]) }; // gltf rotations are quarternions
    glm::mat4x4 rotationMat = glm::mat4x4(quaternion); // convert from quaternion to mat4x4

    // scale
    glm::mat4x4 scaleMat = glm::scale(identity, glm::vec3(scale[0], scale[1], scale[2]));
    return translateMat * rotationMat * scaleMat;
}

inline glm::mat4x4 gltfToGLM(const tinygltf::Node & node)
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

inline VkDeviceAddress bufferAddress(const VkDevice device, VkBuffer buffer)
{
    VkBufferDeviceAddressInfo info
    {
        .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .buffer = buffer
    };
    return vkGetBufferDeviceAddress(device, &info);
}

inline ImportedTexture LoadTexture(const char* path, TextureType type)
{
    int w, h, c;
    stbi_uc* data = stbi_load(path, &w, &h, &c, STBI_rgb_alpha);
    if (!data) throw std::runtime_error(std::string("Failed to load texture ") + path);

    ImportedTexture tex{};
    tex.type = type;
    tex.texWidth = static_cast<uint32_t>(w);
    tex.texHeight = static_cast<uint32_t>(h);
    tex.pixels.assign(data, data + size_t(w) * h * 4);
    stbi_image_free(data);

    return tex;
}

inline ImportedTexture LoadHDR(const std::string& path)
{
    int w, h, c;
    float* data = stbi_loadf(path.c_str(), &w, &h, &c, 4); // linear float RGBA
    if (!data) throw std::runtime_error("Failed to load HDR: " + path);

    ImportedTexture tex{};
    tex.type = TextureType::HDR;
    tex.texWidth = static_cast<uint32_t>(w);
    tex.texHeight = static_cast<uint32_t>(h);
    tex.pixels.resize(size_t(w) * h * 4 * sizeof(uint16_t));

    uint16_t* dst = reinterpret_cast<uint16_t*>(tex.pixels.data());
    for (size_t i = 0; i < size_t(w) * h * 4; ++i) dst[i] = glm::packHalf1x16(data[i]);
    stbi_image_free(data);
    return tex;
}