cmake_minimum_required(VERSION 3.28)
project(town LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- Third-party (fetched) -------------------------------------------------
include(FetchContent)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.2.30.tar.gz
  SYSTEM)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
  URL https://github.com/g-truc/glm/archive/refs/tags/1.0.3.tar.gz
  SYSTEM)

FetchContent_Declare(imgui
  URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.9.tar.gz)

FetchContent_MakeAvailable(SDL3 glm imgui)

# ImGui has no CMake build of its own: compile the core plus SDL3/OpenGL3 backends.
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static)

# ---- Third-party (vendored) ------------------------------------------------
add_library(glad STATIC third_party/glad/src/gl.c)
target_include_directories(glad SYSTEM PUBLIC third_party/glad/include)

# ---- Our code --------------------------------------------------------------
add_executable(town src/main.cpp src/gl.cpp)
target_link_libraries(town PRIVATE SDL3::SDL3-static glm::glm glad imgui)
target_compile_options(town PRIVATE -Wall -Wextra -Werror)
target_link_options(town PRIVATE -static)

# Debug: undefined-behaviour checks that trap (no runtime library needed),
# plus bounds-checked standard containers.
target_compile_options(town PRIVATE
  $<$<CONFIG:Debug>:-fsanitize=undefined -fsanitize-trap=undefined>)
target_compile_definitions(town PRIVATE
  $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>)
