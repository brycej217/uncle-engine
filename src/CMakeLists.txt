cmake_minimum_required(VERSION 4.0)

find_package(Vulkan REQUIRED COMPONENTS glslc)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)
find_package(meshoptimizer CONFIG REQUIRED)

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

# Shaders
set(SHADER_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_OUT_DIR})

set(SPV_FILES)
set(SHADER_SOURCES ${SHADER_SRC_DIR}/common.glsl)

set(SHADER_SOURCES
    shaders/vertex.glsl
    shaders/fragment.glsl)

function(add_shader src stage out)
    set(input  ${SHADER_SRC_DIR}/${src})
    set(output ${SHADER_OUT_DIR}/${out}.spv)
    add_custom_command(
        OUTPUT  ${output}
        COMMAND ${Vulkan_GLSLC_EXECUTABLE}
                -fshader-stage=${stage}
                --target-env=vulkan1.3
                -I ${SHADER_SRC_DIR}
                -MD -MF ${output}.d
                -o ${output} ${input}
        DEPENDS ${input}
        DEPFILE ${output}.d
        COMMENT "glslc ${src} -> ${out}.spv"
        VERBATIM
    )
    set(SPV_FILES      ${SPV_FILES} ${output}     PARENT_SCOPE)
    set(SHADER_SOURCES ${SHADER_SOURCES} ${input} PARENT_SCOPE)
endfunction()

add_shader(vertex.glsl       vert vert)
add_shader(fragment.glsl     frag frag)
add_shader(shadow.glsl       vert shadow)
add_shader(sky_vert.glsl     vert sky_vert)
add_shader(sky_frag.glsl     frag sky_frag)
add_shader(cull.glsl         comp cull)
add_shader(placement.glsl    comp place)
add_shader(heightfield.glsl  comp heightfield)
add_shader(hydraulic.glsl    comp hydraulic)
add_shader(terrainbuild.glsl comp terrainbuild)
add_shader(density.glsl      comp density)
add_shader(scatter.glsl      comp scatter)

add_custom_target(Shaders ALL DEPENDS ${SPV_FILES})

add_executable(UncleEngine
    ${CORE_SOURCES}
    ${CORE_HEADERS}
    ${ECS_SOURCES}
    ${ECS_HEADERS}
    ${SHADER_SOURCES}
)
add_dependencies(UncleEngine Shaders) # shaders always build before the exe

# code loads shaders from shader out dir
target_compile_definitions(UncleEngine PRIVATE UNCLE_SHADER_DIR="${SHADER_OUT_DIR}/")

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
    meshoptimizer::meshoptimizer
)

target_include_directories(UncleEngine PRIVATE
    ${Stb_INCLUDE_DIR}
    ${TINYGLTF_INCLUDE_DIR}
)