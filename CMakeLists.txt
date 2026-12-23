cmake_minimum_required(VERSION 3.28)
project(town LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)  # no C++ modules: skip the scan step (and allow unity builds)
# Build speed, for every target (ours and fetched): Debug keeps line tables only (backtraces and
# stepping by line, no variables: the debugger is rarely used); Release is -O2 (as fast here as
# -O3, measured with --flyover).
set(CMAKE_C_FLAGS_DEBUG "-gline-tables-only")
set(CMAKE_CXX_FLAGS_DEBUG "-gline-tables-only")
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG -fdeclspec")
set(CMAKE_LINKER_TYPE LLD)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target architecture")
endif()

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

# Jolt uses doubles for world positions in the extended travel regions.
set(DOUBLE_PRECISION ON CACHE BOOL "" FORCE)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(JoltPhysics
  URL https://github.com/jrouwe/JoltPhysics/archive/refs/tags/v5.3.0.tar.gz
  SOURCE_SUBDIR Build
  SYSTEM)

FetchContent_MakeAvailable(SDL3 glm imgui JoltPhysics)
# Debug Jolt at -O1 too: unoptimised it dominates the physics tests, and we never step into it.
target_compile_options(Jolt PRIVATE $<$<CONFIG:Debug>:-O1>)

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

add_library(stb STATIC third_party/stb/stb_impl.c)
target_include_directories(stb SYSTEM PUBLIC third_party/stb)

# ---- Our code --------------------------------------------------------------
# Flags for every target we write: zero warnings; Debug adds undefined-behaviour
# checks that trap (no runtime library needed) and bounds-checked std containers, at -O1
# (the checks still run; unoptimised glm and generation code made the debug suite crawl).
# The assertions make us instantiate std::string ourselves, and optimised clang puts its cold
# _M_replace_cold in .text$unlikely$, which ld does not merge with libstdc++.a's copy (multiple
# definition): no hot / cold section prefixes.
function(town_options target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Werror
    $<$<CONFIG:Debug>:-O1 -fsanitize=undefined -fsanitize-trap=undefined>
    "$<$<CONFIG:Debug>:SHELL:-mllvm -profile-guided-section-prefix=false>")
  target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>)
  if(target STREQUAL "town_shader_source")
    return()
  endif()
  target_precompile_headers(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/src/pch.hpp>")
  if(NOT target STREQUAL "town_generation" AND NOT target STREQUAL "town_render" AND NOT target STREQUAL "town_stream")
    target_compile_definitions(${target} PRIVATE TOWN_PHYSICS_PCH)
  endif()
endfunction()

# Seeded planning and content generation, with GLM as its only dependency.
add_library(town_generation STATIC
    src/city_plan.cpp src/scene.cpp src/mesh.cpp src/world_far.cpp src/terrain.cpp src/terrain_massif.cpp src/watershed.cpp src/neighbourhood.cpp
    src/roads.cpp src/road_links.cpp src/river_bridges.cpp src/highway.cpp src/grade.cpp src/streets.cpp
    src/plots.cpp src/parking_sites.cpp src/fields.cpp src/tracks.cpp src/wild.cpp
    src/route.cpp src/towns.cpp src/metro.cpp src/layout.cpp src/regions.cpp
    src/plan.cpp src/lakes.cpp src/news.cpp src/railway.cpp src/terrain_cut.cpp src/airfields.cpp
    src/harbour.cpp src/gen/interior.cpp src/gen/interior_layout.cpp src/gen/colliders.cpp src/gen/car.cpp
    src/gen/car_body.cpp src/gen/car_interior.cpp src/gen/parking.cpp src/gen/parking_lots.cpp src/gen/signs.cpp
    src/gen/airfield.cpp src/gen/harbour.cpp src/gen/boat.cpp src/gen/aircraft.cpp src/gen/shapes.cpp
    src/gen/shopfront.cpp src/gen/train.cpp src/gen/news.cpp src/gen/railway.cpp src/gen/cell.cpp src/gen/distant_building.cpp
    src/gen/city_ground.cpp src/gen/metro_skyline.cpp src/gen/square.cpp src/gen/fence.cpp src/gen/yard.cpp
    src/gen/rural.cpp src/gen/road_mesh.cpp src/gen/road_corner.cpp src/gen/terrain_mesh.cpp src/gen/field_mesh.cpp
    src/gen/plants.cpp src/gen/plant_parts.cpp src/gen/tree.cpp src/gen/bush.cpp src/gen/vegetation.cpp
    src/gen/forest.cpp src/gen/grass.cpp src/gen/windows.cpp src/gen/windows_compound.cpp src/gen/facade.cpp
    src/gen/building.cpp src/gen/office.cpp src/gen/highrise.cpp src/gen/victorian.cpp src/gen/barn.cpp
    src/gen/shed.cpp src/gen/warehouse.cpp src/gen/civic.cpp src/gen/villa.cpp src/gen/flex.cpp
    src/gen/viaduct.cpp)
target_include_directories(town_generation PUBLIC src)
target_link_libraries(town_generation PUBLIC glm::glm)
town_options(town_generation)

add_library(town_stream STATIC src/world.cpp src/world_content.cpp src/vertex_pack.cpp)
target_link_libraries(town_stream PUBLIC town_generation)
town_options(town_stream)

add_library(town_shader_source STATIC src/shader_src.cpp)
target_include_directories(town_shader_source PUBLIC src)
town_options(town_shader_source)

add_library(townlib STATIC
    src/shipping.cpp src/boats.cpp
    src/boat_physics.cpp src/map_image.cpp src/physics.cpp src/player.cpp src/vehicle.cpp
    src/cars.cpp src/boarding.cpp src/traffic/lanes.cpp src/traffic/driver.cpp src/traffic/traffic.cpp
    src/crowd/sidewalks.cpp src/crowd/walker.cpp src/crowd/crowd.cpp src/crowd/hostility.cpp src/play.cpp
    src/play_board.cpp src/play_population.cpp src/aircraft.cpp src/planes.cpp src/trains.cpp
    src/play_hits.cpp src/play_health.cpp src/play_interior.cpp src/play_weapons.cpp src/weapons.cpp
    src/crash.cpp src/fences.cpp src/bushes.cpp src/fx/particles.cpp src/anim/rig.cpp
    src/anim/animator.cpp src/anim/human.cpp src/anim/human_clips.cpp src/anim/human_seated.cpp src/anim/skin_builder.cpp
    src/anim/human_mesh.cpp src/anim/human_head.cpp src/anim/human_hair.cpp src/anim/look.cpp src/people.cpp
    src/ragdoll.cpp src/missions/mission.cpp src/missions/generate.cpp src/missions/progress.cpp src/missions/director.cpp
    src/missions/givers.cpp src/audio/babble.cpp src/audio/mixer.cpp src/audio/effects.cpp src/audio/ambience.cpp)
target_link_libraries(townlib PUBLIC town_stream Jolt)
town_options(townlib)

add_library(town_render STATIC
    src/gl.cpp src/renderer.cpp src/renderer_far.cpp src/renderer_alpha.cpp src/renderer_actors.cpp src/renderer_shadows.cpp
    src/cell_meshes.cpp src/instancing.cpp src/impostors.cpp src/ocean.cpp src/markers.cpp
    src/particle_pass.cpp src/cloud_pass.cpp src/sky.cpp src/materials.cpp src/skinned.cpp)
target_link_libraries(town_render PUBLIC town_generation glad stb PRIVATE town_shader_source)
town_options(town_render)

add_executable(town src/main.cpp src/app_window.cpp src/speaker.cpp src/sounds.cpp)
target_link_libraries(town PRIVATE townlib town_render SDL3::SDL3-static imgui)
target_compile_definitions(town PRIVATE TOWN_SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders")
if(APPLE)
endif()
if(NOT APPLE)
    target_link_options(town PRIVATE -static)
endif()
town_options(town)

# ---- Tests -----------------------------------------------------------------
enable_testing()
set(TOWN_TEST_FILES tests/test_camera.cpp tests/test_shader_src.cpp
    tests/test_shadow.cpp tests/test_sh.cpp tests/test_rng.cpp
    tests/test_grid.cpp tests/test_regions.cpp tests/test_harbour.cpp tests/test_boats.cpp tests/test_world.cpp tests/test_stream_policy.cpp tests/test_far.cpp tests/test_wild.cpp tests/test_towns.cpp tests/test_railway.cpp tests/test_trains.cpp tests/test_cull.cpp
    tests/test_mesh.cpp tests/test_ground_surface.cpp tests/test_gen.cpp tests/test_cell.cpp tests/test_cell_detail.cpp tests/test_crops.cpp
    tests/test_terrain.cpp tests/test_terrain_mesh.cpp tests/test_watershed.cpp
    tests/test_neighbourhood.cpp tests/test_roads.cpp tests/test_highway.cpp tests/test_map.cpp tests/test_bushes.cpp tests/test_particles.cpp tests/test_road_mesh.cpp tests/test_parking.cpp
    tests/test_plants.cpp tests/test_tree_lod.cpp tests/test_vertex.cpp tests/test_physics.cpp tests/test_play.cpp tests/test_interiors.cpp tests/test_weapons.cpp tests/test_cars.cpp tests/test_boarding.cpp tests/test_anim.cpp tests/test_vehicle.cpp tests/test_aircraft.cpp tests/test_traffic.cpp tests/test_crowd.cpp tests/test_crowd_response.cpp tests/test_human.cpp tests/test_ragdoll.cpp tests/test_crash.cpp tests/test_fences.cpp tests/test_missions.cpp tests/test_mission_play.cpp tests/test_audio.cpp
    tests/test_traffic_sampling.cpp tests/test_handgun_accuracy.cpp tests/test_steering.cpp tests/test_urban_area.cpp tests/test_vehicle_resistance.cpp tests/test_window_continuity.cpp)
add_executable(town_tests tests/test_main.cpp ${TOWN_TEST_FILES})
target_include_directories(town_tests SYSTEM PRIVATE third_party/doctest)
target_link_libraries(town_tests PRIVATE townlib town_shader_source)
# target_link_options(town_tests PRIVATE -static)
town_options(town_tests)
# Related plan-heavy files share the process-local immutable fixtures. Cheap suites
# retain individual CTest names; every group has case-level fast and full selections.
set(TOWN_PLAN_core map wild towns railway trains neighbourhood roads)
set(TOWN_PLAN_geometry cell cell_detail crops terrain_mesh road_mesh parking plants tree_lod highway)
set(TOWN_PLAN_gameplay harbour boats bushes physics play weapons cars boarding aircraft traffic crowd fences missions mission_play audio vertex)
set(TOWN_PLAN_regions regions far world stream_policy watershed)
set(TOWN_GROUPED)
foreach(group core geometry gameplay regions)
  set(filters)
  foreach(name IN LISTS TOWN_PLAN_${group})
    list(APPEND filters "*/tests/test_${name}.cpp")
    list(APPEND TOWN_GROUPED ${name})
  endforeach()
  list(JOIN filters "," filter)
  add_test(NAME plan_${group} COMMAND town_tests --source-file=${filter} --test-suite-exclude=benchmark)
  set_tests_properties(plan_${group} PROPERTIES LABELS "full;${group}")
  add_test(NAME fast_${group} COMMAND town_tests --source-file=${filter} --test-suite-exclude=full,benchmark)
  set_tests_properties(fast_${group} PROPERTIES LABELS "fast;${group}")
endforeach()
foreach(file IN LISTS TOWN_TEST_FILES)
  get_filename_component(name ${file} NAME_WE)
  string(REPLACE "test_" "" name ${name})
  if(name IN_LIST TOWN_GROUPED)
    continue()
  endif()
  add_test(NAME ${name} COMMAND town_tests --source-file=*/${file} --test-suite-exclude=benchmark)
  set_tests_properties(${name} PROPERTIES LABELS "fast;full;${name}")
endforeach()
add_test(NAME plan_benchmark COMMAND town_tests --test-suite=benchmark --duration)
set_tests_properties(plan_benchmark PROPERTIES LABELS "benchmark" RUN_SERIAL TRUE)

# Optional graphics regression; requires an OpenGL 4.6 context, no benchmark or visible window.
option(TOWN_GPU_TESTS "Build GPU compositing regression checks" OFF)
if(TOWN_GPU_TESTS)
  add_executable(town_render_tests tests/render_transitions.cpp)
  target_link_libraries(town_render_tests PRIVATE town_shader_source glad SDL3::SDL3-static)
  target_compile_options(town_render_tests PRIVATE -Wall -Wextra -Werror
    $<$<CONFIG:Debug>:-O1 -fsanitize=undefined -fsanitize-trap=undefined>
    "$<$<CONFIG:Debug>:SHELL:-mllvm -profile-guided-section-prefix=false>")
  target_compile_definitions(town_render_tests PRIVATE
    TOWN_SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders"
    TOWN_TEST_SHADER_DIR="${CMAKE_SOURCE_DIR}/tests/shaders"
    $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>)
  # target_link_options(town_render_tests PRIVATE -static)
  add_test(NAME render_transitions COMMAND town_render_tests)
  set_tests_properties(render_transitions PROPERTIES LABELS "gpu" RUN_SERIAL TRUE)
endif()
