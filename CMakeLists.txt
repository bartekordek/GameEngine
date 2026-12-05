#cmake -DCMAKE_BUILD_TYPE=Debug
cmake_minimum_required(VERSION 3.0.0)

include(deps/CUL/cmake/CULConfigurations.cmake)
include(deps/CUL/cmake/CULTargetHelpers.cmake)
include(cmake/GameEngineTargetHelpers.cmake)

project(game_engine_main)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(OGLW_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(OGLW_BUILD_ROOT ${CMAKE_SOURCE_DIR})
set(OGLW_RES_DIR ${OGLW_ROOT}/res)
set(ENV{OGLW_RES_DIR} ${OGLW_ROOT}/res)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

set(OGLW_TESTS_RUN_DIR ${OGLW_ROOT}/runDir)
set(OGLW_DEPS_ROOT ${OGLW_ROOT}/deps)
set(OGLW_RES_DIR ${OGLW_ROOT}/res)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/deps/CUL/cmake_modules")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/deps")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake_modules")

set(FREEGLUT_REPLACE_GLUT ON CACHE BOOL "REPLACE GLUT" FORCE)
set(FREEGLUT_BUILD_DEMOS OFF CACHE BOOL "DO NOT BUILD DEMOS" FORCE)
set(FREEGLUT_BUILD_SHARED_LIBS OFF CACHE BOOL "DO NOT BUILD SHARED" FORCE)
add_subdirectory(${OGLW_DEPS_ROOT}/freeglut-3.2.1)
set_property(TARGET freeglut_static PROPERTY FOLDER "deps")

# Add sub directories
set( SDL2_INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL/include )

find_package(Vulkan COMPONENTS glslc)

set(SDL_ALSA OFF CACHE BOOL "Disable SDL_FILESYSTEM in SDL" FORCE)
set(SDL_CLOCK_GETTIME OFF CACHE BOOL "Disable clock_gettime in SDL" FORCE)
set(SDL_FILESYSTEM OFF CACHE BOOL "Disable SDL_FILESYSTEM in SDL" FORCE)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
if(Vulkan_FOUND)
set(SDL_VIDEO_VULKAN ON CACHE BOOL "" FORCE)
else()
set(SDL_VIDEO_VULKAN OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory( ${CMAKE_CURRENT_SOURCE_DIR}/deps/SDL )
set_property(TARGET sdl_headers_copy PROPERTY FOLDER "deps/SDL2")
set_property(TARGET SDL2 PROPERTY FOLDER "deps/SDL2")
set_property(TARGET SDL2-static PROPERTY FOLDER "deps/SDL2")
set_property(TARGET uninstall PROPERTY FOLDER "deps/SDL2")


add_subdirectory(deps)
set_property(TARGET LOGLW-AdditionalDeps PROPERTY FOLDER "deps")

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/deps/CUL)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/deps/rapidobj)

message("Adding modules...")
set(ADDITIOANL_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/cmake_modules)
message("Additional modules path: ${ADDITIOANL_MODULES}")
list(APPEND CMAKE_MODULE_PATH "${ADDITIOANL_MODULES}")
include(${ADDITIOANL_MODULES}/Findfreeglut.cmake)

find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)
find_package(freeglut REQUIRED)


set(GLM_INCLUDE_DIR $ENV{GLM_INCLUDE_DIR})
set(GLM_INCLUDE_DIRS $ENV{GLM_INCLUDE_DIRS})

set(GLEW_HOME ${CMAKE_CURRENT_SOURCE_DIR}/deps/glew-2.1.0)
set(ENV{GLEW_HOME} ${GLEW_HOME})
set(GLEW_INCLUDE_DIR ${GLEW_HOME}/include )
set(GLEW_INCLUDE_DIRS ${GLEW_HOME}/include)
list(APPEND CMAKE_MODULE_PATH ${GLEW_HOME})
set(BUILD_UTILS OFF CACHE BOOL "" FORCE)
add_subdirectory(${GLEW_HOME}/build/cmake)

# Silence warnings for GameEngine deps/ (SDL, freeglut, GLEW, imgui, rapidobj, …).
# CUL first-party (libcul*) is excluded so CUL warning cleanup remains visible;
# CUL's nested deps are already silenced by CUL itself.
ge_silence_warnings_for_deps_dir( ${OGLW_DEPS_ROOT} )

option(RENDER_OPENGL_CORE "Enable Opengl" ON)

add_subdirectory(gameengine)

enable_testing()
add_subdirectory(gameengineTests)

if(MSVC)
    add_subdirectory(sample/dx12playground)
    add_subdirectory(sample/test00)
endif()

add_subdirectory(cooker)
add_subdirectory(sample/playgroundApp)
add_subdirectory(sample/snake)
add_subdirectory(sample/UI2D)
add_subdirectory(sample/RayTracingPlayground)
add_subdirectory(sample/RayTracingPlaygroundShader)
if(Vulkan_FOUND)
add_subdirectory(sample/VKTest)
endif()
add_subdirectory(TemplateApp)
add_subdirectory(tools/shader_editor)

set_property(TARGET glew PROPERTY FOLDER "deps")
set_property(TARGET glew_s PROPERTY FOLDER "deps")