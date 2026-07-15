cmake_minimum_required(VERSION 4.0)

find_package(Vulkan REQUIRED)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)

add_executable(UncleEngine
    main.cpp
    app.cpp
    instance.cpp
    device.cpp
    renderer.cpp
    swapchain.cpp
    external.cpp
    scene.cpp
    image.cpp
    resource_manager.cpp
    app.h 
    instance.h
    device.h 
    renderer.h 
    swapchain.h
    entity.h
    component.h
    resource.h
    resource_handle.h
    resource_manager.h
    utils.h
    structs.h
    buffer.h
    scene.h
    image.h
)

target_include_directories(UncleEngine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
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