cmake_minimum_required(VERSION 3.16)
project(TowerDefense C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
add_executable(TowerDefense ${SOURCES} external/glad/src/glad.c)
target_include_directories(TowerDefense PRIVATE include external/glad/include external/glm)

if(WIN32)
    target_include_directories(TowerDefense PRIVATE external/glfw/include)
    if(MSVC)
        target_link_libraries(TowerDefense PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/glfw/lib-vc2022/glfw3.lib")
    else()
        target_link_libraries(TowerDefense PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/glfw/lib-mingw-w64/libglfw3.a")
    endif()
    target_link_libraries(TowerDefense PRIVATE opengl32 gdi32 user32 shell32)
else()
    find_package(OpenGL REQUIRED)
    find_package(glfw3 3.3 REQUIRED)
    target_link_libraries(TowerDefense PRIVATE glfw OpenGL::GL)
    # Assimp (caricamento modelli .obj): su macOS con `brew install assimp`
    find_package(assimp REQUIRED)
    target_link_libraries(TowerDefense PRIVATE assimp::assimp)
endif()

target_compile_definitions(TowerDefense PRIVATE GL_SILENCE_DEPRECATION
    SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders/"
    ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/"
    RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/")
set_target_properties(TowerDefense PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
