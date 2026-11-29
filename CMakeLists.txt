cmake_minimum_required(VERSION 3.16)

project(TowerDefenseStarter C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(OpenGL REQUIRED)

# GLFW: se è installato (es. Homebrew su Mac) lo usa, altrimenti lo scarica e lo compila (Windows/Linux).
find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
    include(FetchContent)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG        3.4)
    FetchContent_MakeAvailable(glfw)
endif()

add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)

add_executable(td_demo
    src/main.cpp
    src/render/Shader.cpp
    src/render/Mesh.cpp
    src/render/Camera.cpp
    src/render/Renderer.cpp
    src/game/Game.cpp
)

target_include_directories(td_demo PRIVATE src external)

target_compile_definitions(td_demo PRIVATE
    GL_SILENCE_DEPRECATION
    SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders/")

if(MSVC)
    target_compile_options(td_demo PRIVATE /W4)
else()
    target_compile_options(td_demo PRIVATE -Wall -Wextra)
endif()

target_link_libraries(td_demo PRIVATE glad glfw OpenGL::GL)

set_target_properties(td_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
# Con MSVC (generatore multi-config) l'exe finirebbe in build/Debug/: lo teniamo in build/ come su Mac.
foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(td_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${cfg} ${CMAKE_BINARY_DIR})
endforeach()
