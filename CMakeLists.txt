cmake_minimum_required(VERSION 3.20)
project(stugx_game LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 3.4
)
FetchContent_MakeAvailable(glfw)

find_package(OpenGL REQUIRED)

add_executable(stugx_game
  src/main.cpp
  src/Game.cpp
)

target_include_directories(stugx_game PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(stugx_game PRIVATE glfw OpenGL::GL)

target_compile_definitions(stugx_game PRIVATE
  SKILL_QUEST_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)

if (MSVC)
  target_compile_options(stugx_game PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(stugx_game PRIVATE -Wall -Wextra -pedantic)
endif()
