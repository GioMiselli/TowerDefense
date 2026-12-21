cmake_minimum_required(VERSION 3.16)
project(TowerDefense C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# file sorgente compilati (elencati a mano, così si vede cosa entra nel programma)
set(SOURCES
    src/TowerDefense.cpp
    src/stb_image.cpp
)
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
    # Assimp e irrKlang: presi dalle demo del corso; le dll vanno accanto all'eseguibile
    target_include_directories(TowerDefense PRIVATE external/assimp/include)
    target_link_libraries(TowerDefense PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/assimp/lib/assimp-vc143-mt.lib")
    add_custom_command(TARGET TowerDefense POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/external/assimp/bin/assimp-vc143-mt.dll"
            "$<TARGET_FILE_DIR:TowerDefense>")
    target_include_directories(TowerDefense PRIVATE external/irrklang/include)
    target_link_libraries(TowerDefense PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/external/irrklang/lib/irrKlang.lib")
    target_compile_definitions(TowerDefense PRIVATE USE_SOUND)
    add_custom_command(TARGET TowerDefense POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/external/irrklang/bin/irrKlang.dll"
            "$<TARGET_FILE_DIR:TowerDefense>")
else()
    find_package(OpenGL REQUIRED)
    find_package(glfw3 3.3 REQUIRED)
    target_link_libraries(TowerDefense PRIVATE glfw OpenGL::GL)
    # su macOS: brew install glfw assimp
    find_package(assimp REQUIRED)
    target_link_libraries(TowerDefense PRIVATE assimp::assimp)
endif()

target_compile_definitions(TowerDefense PRIVATE GL_SILENCE_DEPRECATION
    SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders/"
    RESOURCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/"
    MEDIA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/media/")
set_target_properties(TowerDefense PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
