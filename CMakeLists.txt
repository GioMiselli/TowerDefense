cmake_minimum_required(VERSION 3.16)

project(TowerDefenseStarter C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(OpenGL REQUIRED)

find_package(glfw3 3.3 REQUIRED)

add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)

add_executable(td_demo
    src/main.cpp
    src/render/Shader.cpp
    src/render/Mesh.cpp
    src/render/Camera.cpp
    src/render/Renderer.cpp
    src/game/Grid.cpp
    src/game/WaveManager.cpp
    src/game/Game.cpp
)

target_include_directories(td_demo PRIVATE src external)

target_compile_definitions(td_demo PRIVATE
    GL_SILENCE_DEPRECATION
    SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders/")

target_compile_options(td_demo PRIVATE -Wall -Wextra)

target_link_libraries(td_demo PRIVATE glad glfw OpenGL::GL)

set_target_properties(td_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
