cmake_minimum_required(VERSION 3.16)
project(CubeCollector3D C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(GLAD_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad)
set(GLFW_DIR   ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glfw)
set(GLM_DIR    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glm)

add_executable(CubeCollector3D
    src/main.cpp
    ${GLAD_DIR}/src/glad.c
)

target_include_directories(CubeCollector3D PRIVATE
    src
    ${GLAD_DIR}/include
    ${GLFW_DIR}/include
    ${GLM_DIR}
)

if(WIN32)
    # Prebuilt GLFW shipped on disk is a MinGW import/static library.
    target_link_libraries(CubeCollector3D PRIVATE
        ${GLFW_DIR}/lib-mingw-w64/libglfw3.a
        opengl32
        gdi32
        winmm
    )
else()
    find_package(glfw3 3.3 REQUIRED)
    target_link_libraries(CubeCollector3D PRIVATE glfw OpenGL::GL)
endif()

if(MINGW)
    target_link_options(CubeCollector3D PRIVATE -static -static-libgcc -static-libstdc++)
endif()
