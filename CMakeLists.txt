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

FetchContent_MakeAvailable(SDL3 glm)

# ---- Third-party (vendored) ------------------------------------------------
add_library(glad STATIC third_party/glad/src/gl.c)
target_include_directories(glad SYSTEM PUBLIC third_party/glad/include)

# ---- Our code --------------------------------------------------------------
add_executable(town src/main.cpp)
target_link_libraries(town PRIVATE SDL3::SDL3-static glm::glm glad)
target_compile_options(town PRIVATE -Wall -Wextra -Werror)
target_link_options(town PRIVATE -static)

# Debug: undefined-behaviour checks that trap (no runtime library needed),
# plus bounds-checked standard containers.
target_compile_options(town PRIVATE
  $<$<CONFIG:Debug>:-fsanitize=undefined -fsanitize-trap=undefined>)
target_compile_definitions(town PRIVATE
  $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>)
