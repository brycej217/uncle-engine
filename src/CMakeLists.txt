cmake_minimum_required(VERSION 4.0)

add_executable(UncleEngine
    main.cpp
    entity.h
    component.h
    resource.h
    resource_handle.h
    resource_manager.h
)

target_include_directories(UncleEngine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})