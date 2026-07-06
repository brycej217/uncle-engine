cmake_minimum_required(VERSION 4.0)

add_executable(UncleEngine
    main.cpp
    entity.h
    component.h
)

target_include_directories(UncleEngine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})