cmake_minimum_required(VERSION 4.0)

find_package(Vulkan REQUIRED COMPONENTS glslc)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)

set(CORE_SOURCES
    main.cpp
    app.cpp
    instance.cpp
    device.cpp
    renderer.cpp
    swapchain.cpp
    external.cpp
    image.cpp
    camera.cpp
    resources.cpp
    assets.cpp
    gltf_importer.cpp 
    scene.cpp 
    terrain.cpp
)

set(CORE_HEADERS
    app.h
    instance.h
    device.h
    renderer.h
    swapchain.h
    utils.h
    structs.h
    buffer.h
    image.h
    config.h
    camera.h
    terrain.h
    pool.h
    resources.h
    assets.h 
    gltf_importer.h
    scene.h 
)

set(ECS_SOURCES
)

set(ECS_HEADERS
    ecs/entity.h
    ecs/component.h
)

set(SHADER_SOURCES
    shaders/vertex.glsl
    shaders/fragment.glsl)

add_executable(UncleEngine
    ${CORE_SOURCES}
    ${CORE_HEADERS}
    ${ECS_SOURCES}
    ${ECS_HEADERS}
    ${SHADER_SOURCES}
)

source_group("ECS\\Source Files" FILES ${ECS_SOURCES})
source_group("ECS\\Header Files" FILES ${ECS_HEADERS})
source_group("Shaders" FILES ${SHADER_SOURCES})
source_group("Source Files" FILES ${CORE_SOURCES})
source_group("Header Files" FILES ${CORE_HEADERS})

target_include_directories(UncleEngine PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/ecs
)

target_link_libraries(UncleEngine PRIVATE 
    Vulkan::Vulkan
    glfw
    glm::glm
    GPUOpen::VulkanMemoryAllocator
)

target_include_directories(UncleEngine PRIVATE
    ${Stb_INCLUDE_DIR}
    ${TINYGLTF_INCLUDE_DIR}
)