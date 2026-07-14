/*
* File which implements external header only libraries.
* Define preprocessors cause function definitions to become implemented in target file.
* 
* For other files, simply include the corresponding header, the linker will resolve everything to
* this file when searching for definitions.
*/

#define VMA_IMPLEMENTATION
#include "vma/vk_mem_alloc.h"

#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <tiny_gltf.h> // tiny gltf also defines stb symbols so no need for separate include

#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>