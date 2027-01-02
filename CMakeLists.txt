cmake_minimum_required(VERSION 3.28)
project(town LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_C_FLAGS_DEBUG "-gline-tables-only")
set(CMAKE_CXX_FLAGS_DEBUG "-gline-tables-only")
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG -fdeclspec")
set(CMAKE_LINKER_TYPE LLD)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Target architecture")
    # An explicit SDK keeps Apple Clang from adding -L/usr/local/lib at link time.
    if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND NOT CMAKE_OSX_SYSROOT)
        execute_process(COMMAND xcrun --show-sdk-path OUTPUT_VARIABLE town_sdk
                        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        add_link_options(-isysroot "${town_sdk}")
    endif()
endif()


set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
set(SDL_REVISION "SDL-3.2.30-f5e5f6588921" CACHE STRING "" FORCE)
add_subdirectory(third_party/SDL SYSTEM EXCLUDE_FROM_ALL)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glm SYSTEM EXCLUDE_FROM_ALL)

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
add_subdirectory(third_party/JoltPhysics/Build SYSTEM EXCLUDE_FROM_ALL)
# Debug Jolt at -O1 too: unoptimised it dominates the physics tests, and we never step into it.
target_compile_options(Jolt PRIVATE $<$<CONFIG:Debug>:-O1>)

set(imgui_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static)

add_library(stb STATIC third_party/stb/stb_impl.c)
target_include_directories(stb SYSTEM PUBLIC third_party/stb)

# ---- Our code --------------------------------------------------------------
# Flags for every target we write: zero warnings; Debug adds undefined-behaviour
# checks that report to stderr and exit on the first failure, plus bounds-checked std containers at -O1
# (the checks still run; unoptimised glm and generation code made the debug suite crawl).
# The assertions make us instantiate std::string ourselves, and optimised clang puts its cold
# _M_replace_cold in .text$unlikely$, which ld does not merge with libstdc++.a's copy (multiple
# definition): no hot / cold section prefixes.
function(town_options target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Werror
    $<$<CONFIG:Debug>:-O1 -fsanitize=undefined -fno-sanitize-recover=undefined>
    "$<$<CONFIG:Debug>:SHELL:-mllvm -profile-guided-section-prefix=false>")
  get_target_property(target_type ${target} TYPE)
  if(target_type STREQUAL "EXECUTABLE")
    target_link_options(${target} PRIVATE $<$<CONFIG:Debug>:-fsanitize=undefined>)
    if(APPLE)
      target_sources(${target} PRIVATE $<$<CONFIG:Debug>:${CMAKE_CURRENT_SOURCE_DIR}/src/ubsan_options.cpp>)
    endif()
  endif()
  target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>)
  if(target STREQUAL "town_shader_source" OR target STREQUAL "town_vulkan_shaders"
      OR target STREQUAL "town_vulkan" OR target STREQUAL "town_vulkan_window_test")
    return()
  endif()
  target_precompile_headers(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/src/pch.hpp>")
  if(NOT target STREQUAL "town_generation" AND NOT target STREQUAL "town_render" AND NOT target STREQUAL "town_stream")
    target_compile_definitions(${target} PRIVATE TOWN_PHYSICS_PCH)
  endif()
endfunction()

add_library(town_generation STATIC
    src/gen/military.cpp src/anim/field_kit.cpp src/anim/rig.cpp
    src/horse.cpp src/horse_model.cpp
    src/anim/human.cpp src/anim/human_clips.cpp src/anim/human_seated.cpp src/anim/skin_builder.cpp
    src/anim/human_mesh.cpp src/anim/human_head.cpp src/anim/human_hair.cpp src/anim/look.cpp
    src/city_plan.cpp src/mesh.cpp src/world_far.cpp src/terrain.cpp src/terrain_relief.cpp src/small_lakes.cpp src/terrain_massif.cpp src/watershed.cpp src/neighbourhood.cpp
    src/quarry.cpp src/quarry_survey.cpp src/gen/quarry.cpp
    src/roads.cpp src/road_links.cpp src/interchanges.cpp src/river_bridges.cpp src/highway.cpp src/grade.cpp src/streets.cpp
    src/plots.cpp src/parking_sites.cpp src/fields.cpp src/tracks.cpp src/wild.cpp
    src/route.cpp src/intercity.cpp src/country_roads.cpp src/country_links.cpp src/towns.cpp src/metro.cpp src/district_field.cpp src/layout.cpp src/regions.cpp
    src/province_plan.cpp src/province_survey.cpp src/province_routes.cpp src/province_rail.cpp src/province_towns.cpp
    src/plan.cpp src/precinct.cpp src/plan_roads.cpp src/waterfront.cpp src/gen/boardwalk.cpp src/showrooms.cpp src/lakes.cpp src/news.cpp src/railway.cpp src/terrain_cut.cpp src/airfields.cpp
    src/harbour.cpp src/gen/interior.cpp src/gen/interior_plan.cpp src/gen/interior_layout.cpp src/gen/occupants.cpp src/gen/colliders.cpp src/gen/craters.cpp src/gen/ruins.cpp src/gen/rubble_wall.cpp src/gen/car.cpp
    src/gen/car_body.cpp src/gen/car_interior.cpp src/gen/parking.cpp src/gen/parking_lots.cpp src/gen/signs.cpp
    src/abandoned.cpp src/gen/abandoned.cpp src/gen/city_meadow.cpp
    src/gen/airfield.cpp src/gen/airport_carts.cpp src/gen/wheel_loader.cpp src/gen/formula.cpp src/gen/harbour.cpp src/gen/boat.cpp src/gen/aircraft.cpp src/gen/shapes.cpp
    src/gen/shopfront.cpp src/gen/showroom.cpp src/gen/train.cpp src/gen/news.cpp src/gen/police_station.cpp src/gen/railway.cpp src/gen/cell.cpp src/gen/cell_plan.cpp src/gen/distant_building.cpp
    src/gen/city_ground.cpp src/gen/metro_skyline.cpp src/gen/square.cpp src/gen/public_space.cpp src/gen/fence.cpp src/gen/yard.cpp src/gen/patio.cpp
    src/gen/rural.cpp src/gen/road_mesh.cpp src/gen/esplanade.cpp src/gen/junction_layout.cpp src/gen/road_corner.cpp src/gen/terrain_mesh.cpp src/gen/field_mesh.cpp
    src/gen/plants.cpp src/gen/props.cpp src/gen/plant_parts.cpp src/gen/tree.cpp src/gen/bush.cpp src/gen/vegetation.cpp
    src/gen/forest.cpp src/gen/grass.cpp src/gen/windows.cpp src/gen/windows_compound.cpp src/gen/facade.cpp
    src/gen/building.cpp src/gen/office.cpp src/gen/highrise.cpp src/gen/victorian.cpp src/gen/barn.cpp
    src/gen/shed.cpp src/gen/warehouse.cpp src/gen/civic.cpp src/gen/villa.cpp src/gen/flex.cpp
    src/gen/armoury.cpp src/gen/dugout.cpp src/gen/dugout_cut.cpp src/gen/viaduct.cpp)
target_include_directories(town_generation PUBLIC src)
target_link_libraries(town_generation PUBLIC glm::glm)
town_options(town_generation)

add_library(town_stream STATIC src/world.cpp src/world_content.cpp src/vertex_pack.cpp)
target_link_libraries(town_stream PUBLIC town_generation)
town_options(town_stream)

add_library(town_shader_source STATIC src/shader_src.cpp)
target_include_directories(town_shader_source PUBLIC src)
town_options(town_shader_source)

# Use only the upstream simulation. Package it with the game so a relocated
# executable never depends on the checkout or a system Lua module path.
find_path(BATTLE_JIT_INCLUDE lua.h PATH_SUFFIXES luajit-2.1 luajit-2.0)
find_library(BATTLE_JIT_LIBRARY NAMES luajit-5.1 luajit)
if(BATTLE_JIT_INCLUDE AND BATTLE_JIT_LIBRARY)
  set(LUA_INCLUDE_DIR "${BATTLE_JIT_INCLUDE}")
  set(LUA_LIBRARIES "${BATTLE_JIT_LIBRARY}")
else()
  find_package(Lua 5.1 REQUIRED)
endif()
set(battle_path "${CMAKE_CURRENT_SOURCE_DIR}/third_party/battle/lua")
set(battle_preload "")
foreach(module terrain relief battle combat command contacts drones governor soldiers supply territory vehicles aircraft)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${battle_path}/${module}.lua")
  file(READ "${battle_path}/${module}.lua" contents)
  string(APPEND battle_preload "R\"battle(package.preload.${module}=function(...)\n${contents}\nend\n)battle\",\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/battle_modules.inc" CONTENT "${battle_preload}")

add_library(townlib STATIC
    src/battle_dig.cpp src/play_dugout.cpp src/battle_crew.cpp
    src/battle_contact.cpp src/battle_ground.cpp src/battle_people.cpp src/battle_response.cpp
    src/fire_history.cpp src/fire_pages.cpp src/fire_season.cpp src/fire_front.cpp
    src/save_store.cpp src/save_codec.cpp src/save_game.cpp src/save_cells.cpp src/save_residency.cpp src/campaign_state.cpp
    src/battlefield.cpp src/campaign.cpp src/battle_site.cpp src/battle_host.cpp src/shipping.cpp src/boats.cpp
    src/boat_physics.cpp src/map_image.cpp src/physics.cpp src/player.cpp src/vehicle.cpp src/vehicle_trailer.cpp src/vehicle_steering.cpp src/vehicle_tires.cpp src/tyre_effects.cpp
    src/burnout.cpp
    src/cars.cpp src/boarding.cpp src/traffic/lanes.cpp src/traffic/driver.cpp src/traffic/traffic.cpp src/traffic/density.cpp
    src/crowd/sidewalks.cpp src/crowd/walker.cpp src/crowd/crowd.cpp src/crowd/hostility.cpp src/play.cpp
    src/police/patrols.cpp src/police/ground.cpp src/police/officer.cpp src/police/flight.cpp src/police/draw.cpp src/police/impact.cpp
    src/play_police.cpp src/play_vehicle_damage.cpp src/play_board.cpp src/driver_pose.cpp src/play_respawn.cpp src/play_drivers.cpp src/residents.cpp src/play_population.cpp src/aircraft.cpp src/rotor.cpp src/planes.cpp src/trains.cpp
    src/play_hits.cpp src/play_health.cpp src/play_descent.cpp src/play_camera.cpp src/play_interior.cpp src/play_showroom.cpp src/play_weapons.cpp src/play_air_weapons.cpp src/play_fire.cpp src/play_ruins.cpp src/fire.cpp src/fire_indoor.cpp src/fire_blast.cpp src/weapons.cpp src/gen/weapon.cpp
    src/crash.cpp src/fences.cpp src/bushes.cpp src/fx/particles.cpp
    src/military_people.cpp src/anim/animator.cpp src/people.cpp
    src/ragdoll.cpp src/missions/mission.cpp src/missions/generate.cpp src/missions/progress.cpp src/missions/director.cpp
    src/missions/givers.cpp src/audio/babble.cpp src/audio/mixer.cpp src/audio/effects.cpp src/audio/ambience.cpp)
target_include_directories(townlib SYSTEM PRIVATE "${LUA_INCLUDE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
find_package(SQLite3 REQUIRED)
target_include_directories(townlib SYSTEM PRIVATE ${SQLite3_INCLUDE_DIRS})
target_link_libraries(townlib PUBLIC town_stream Jolt PRIVATE ${SQLite3_LIBRARIES} ${LUA_LIBRARIES})
town_options(townlib)

set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glslang SYSTEM EXCLUDE_FROM_ALL)
add_subdirectory(third_party/Vulkan-Headers SYSTEM EXCLUDE_FROM_ALL)
if(APPLE OR WIN32)
  add_subdirectory(third_party/Vulkan-Loader SYSTEM EXCLUDE_FROM_ALL)
  if(WIN32)
    set_target_properties(vulkan PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
  endif()
endif()
if(TARGET Vulkan::Loader)
  add_library(imgui_vulkan STATIC "${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp")
  target_link_libraries(imgui_vulkan PUBLIC imgui Vulkan::Loader Vulkan::Headers)
  add_library(town_vulkan STATIC
    src/vulkan_context.cpp src/vulkan_swapchain.cpp src/vulkan_buffer.cpp src/vulkan_pipeline.cpp
    src/vulkan_draw_bindings.cpp src/vulkan_scene_target.cpp src/vulkan_tonemap.cpp src/vulkan_ui.cpp src/vulkan_mesh.cpp
    src/vulkan_texture.cpp src/vulkan_bake.cpp)
  target_include_directories(town_vulkan PUBLIC src)
  target_link_libraries(town_vulkan PUBLIC Vulkan::Loader Vulkan::Headers glm::glm PRIVATE SDL3::SDL3-static town_vulkan_shaders imgui_vulkan)
  town_options(town_vulkan)
endif()

add_library(town_vulkan_shaders STATIC src/vulkan_shader.cpp)
target_link_libraries(town_vulkan_shaders PRIVATE town_shader_source
  glslang::glslang glslang::glslang-default-resource-limits)
town_options(town_vulkan_shaders)

enable_testing()
set(TOWN_TEST_FILES tests/test_police.cpp tests/test_patrols.cpp tests/test_dispatch.cpp tests/test_flare.cpp tests/test_replay.cpp tests/test_replay_damage.cpp tests/test_replay_camera.cpp tests/test_replay_audio.cpp
    tests/test_air_brakes.cpp tests/test_dugout.cpp tests/test_dugout_cut.cpp tests/test_dugout_mesh.cpp tests/test_battle_crew.cpp tests/test_flight_warning.cpp
    tests/test_widebody.cpp tests/test_cargo_ports.cpp tests/test_cabins.cpp tests/test_vehicle_surfaces.cpp tests/test_tyre_effects.cpp
    tests/test_saetta_corner.cpp tests/test_crosstown.cpp tests/test_rural_paving.cpp tests/test_province_roads.cpp tests/test_dirt_surface.cpp tests/test_bike_bumps.cpp tests/test_bike_weave.cpp
    tests/test_craters.cpp tests/test_demolition_mass.cpp tests/test_fire_panels.cpp tests/test_blast_facade.cpp tests/test_ruin_stages.cpp
    tests/test_horses.cpp
    tests/test_flight_hold.cpp tests/test_winter_contact.cpp tests/test_fire_history.cpp tests/test_save_game.cpp tests/test_ground_floor.cpp tests/test_continental.cpp tests/test_airport_carts.cpp tests/test_wheel_loader.cpp tests/test_world_travel.cpp tests/test_tree_strike.cpp tests/test_road_cover.cpp tests/test_swimming.cpp tests/test_parachute.cpp tests/test_air_water_pose.cpp
    tests/test_bikes.cpp tests/test_bike_launch.cpp tests/test_bike_models.cpp tests/test_bike_stability.cpp tests/test_showrooms.cpp tests/test_distant_audio.cpp tests/test_smoke.cpp tests/test_plumes.cpp
    tests/test_turbine.cpp tests/test_battle_contact.cpp tests/test_battle.cpp tests/test_battle_damage.cpp tests/test_hardware.cpp tests/test_uniforms.cpp tests/test_camera.cpp tests/test_shader_src.cpp
    tests/test_shadow.cpp tests/test_daylight.cpp tests/test_sh.cpp tests/test_rng.cpp
    tests/test_headlands.cpp tests/test_provinces.cpp tests/test_grid.cpp tests/test_regions.cpp tests/test_harbour.cpp tests/test_boats.cpp tests/test_world.cpp tests/test_stream_policy.cpp tests/test_far.cpp tests/test_wild.cpp tests/test_towns.cpp tests/test_railway.cpp tests/test_trains.cpp tests/test_cull.cpp
    tests/test_residents.cpp tests/test_occupants.cpp tests/test_apartments.cpp tests/test_precinct.cpp tests/test_mesh.cpp tests/test_ground_surface.cpp tests/test_gen.cpp tests/test_cell.cpp tests/test_cell_detail.cpp tests/test_crops.cpp
    tests/test_abandoned.cpp tests/test_city_meadow.cpp tests/test_urban_relief.cpp tests/test_terrain.cpp tests/test_quarry.cpp tests/test_small_lakes.cpp tests/test_terrain_mesh.cpp tests/test_watershed.cpp
    tests/test_neighbourhood.cpp tests/test_roads.cpp tests/test_highway.cpp tests/test_motorway.cpp tests/test_map.cpp tests/test_map_survey.cpp tests/test_map_highways.cpp tests/test_waterfront.cpp tests/test_minimap_range.cpp tests/test_teleport.cpp tests/test_bushes.cpp tests/test_particles.cpp tests/test_road_mesh.cpp tests/test_road_layout.cpp tests/test_parking.cpp tests/test_driveways.cpp
    tests/test_plants.cpp tests/test_tree_lod.cpp tests/test_vertex.cpp tests/test_physics.cpp tests/test_play.cpp tests/test_interiors.cpp tests/test_workplace.cpp tests/test_weapons.cpp tests/test_air_weapons.cpp tests/test_fire.cpp tests/test_cars.cpp tests/test_boarding.cpp tests/test_anim.cpp tests/test_vehicle.cpp tests/test_aircraft.cpp tests/test_helipad.cpp tests/test_armoury.cpp tests/test_formula.cpp tests/test_beach_planes.cpp tests/test_rotor.cpp tests/test_traffic.cpp tests/test_crowd.cpp tests/test_crowd_response.cpp tests/test_human.cpp tests/test_ragdoll.cpp tests/test_crash.cpp tests/test_fences.cpp tests/test_hedges.cpp tests/test_rainforest.cpp tests/test_understory.cpp tests/test_missions.cpp tests/test_mission_play.cpp tests/test_audio.cpp tests/test_sport_engine.cpp
    tests/test_traffic_sampling.cpp tests/test_traffic_density.cpp tests/test_handgun_accuracy.cpp tests/test_steering.cpp tests/test_urban_area.cpp tests/test_urban_frontage.cpp tests/test_districts.cpp tests/test_vehicle_resistance.cpp tests/test_window_continuity.cpp)
add_executable(town_tests tests/test_main.cpp ${TOWN_TEST_FILES})
target_include_directories(town_tests SYSTEM PRIVATE third_party/doctest ${SQLite3_INCLUDE_DIRS})
target_link_libraries(town_tests PRIVATE townlib town_shader_source town_vulkan_shaders glslang::glslang)
target_compile_definitions(town_tests PRIVATE TOWN_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
town_options(town_tests)
set(TOWN_PLAN_core map map_survey urban_area map_highways waterfront wild towns railway trains neighbourhood roads)
set(TOWN_PLAN_geometry abandoned city_meadow apartments precinct quarry helipad cell cell_detail crops terrain_mesh road_mesh road_cover parking driveways plants tree_lod highway motorway)
set(TOWN_PLAN_gameplay dispatch patrols residents armoury flare formula traffic_sampling camera urban_frontage saetta_corner crosstown rural_paving dirt_surface bike_bumps bike_weave craters fire_panels blast_facade ruin_stages save_game ground_floor continental airport_carts wheel_loader tree_strike parachute widebody cargo_ports showrooms air_brakes dugout battle_crew battle_contact battle battle_damage plumes teleport harbour boats bushes physics play workplace weapons air_weapons fire cars boarding aircraft beach_planes rotor traffic crowd fences missions mission_play audio vertex)
set(TOWN_PLAN_regions world_travel replay_damage regions provinces headlands far world stream_policy watershed)
# Capture the actual full-suite filters for the requirements audit.
function(town_full name labels filter)
  add_test(NAME ${name} COMMAND town_tests "--source-file=${filter}" --test-suite-exclude=benchmark)
  set_tests_properties(${name} PROPERTIES LABELS "full;${labels}")
  set_property(DIRECTORY APPEND PROPERTY TOWN_FULL_FILTERS "${filter}")
endfunction()

set(TOWN_GROUPED)
foreach(group core geometry gameplay regions)
  set(filters)
  foreach(name IN LISTS TOWN_PLAN_${group})
    list(APPEND filters "*/tests/test_${name}.cpp")
    list(APPEND TOWN_GROUPED ${name})
  endforeach()
  list(JOIN filters "," filter)
  town_full(plan_${group} "${group}" "${filter}")
  add_test(NAME fast_${group} COMMAND town_tests --source-file=${filter} --test-suite-exclude=full,benchmark)
  set_tests_properties(fast_${group} PROPERTIES LABELS "fast;${group}")
endforeach()
foreach(file IN LISTS TOWN_TEST_FILES)
  get_filename_component(name ${file} NAME_WE)
  string(REPLACE "test_" "" name ${name})
  if(name IN_LIST TOWN_GROUPED)
    continue()
  endif()
  if(name STREQUAL "urban_relief")
    town_full(${name} "${name}" "*/${file}")
    add_test(NAME fast_${name} COMMAND town_tests "--source-file=*/${file}" --test-suite-exclude=full,benchmark)
    set_tests_properties(fast_${name} PROPERTIES LABELS "fast;${name}")
  else()
    town_full(${name} "fast;${name}" "*/${file}")
  endif()
endforeach()
# Doctest attributes cases in included headers to the header, so none
# of the .cpp filters above see these regional and geometry sweeps.
town_full(plan_headers headers "*/tests/*.hpp")
get_property(full_filters DIRECTORY PROPERTY TOWN_FULL_FILTERS)
add_test(NAME requirements COMMAND "${CMAKE_COMMAND}" "-Drunner=$<TARGET_FILE:town_tests>"
         "-Dfilters=${full_filters}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/requirements.cmake")
set_tests_properties(requirements PROPERTIES LABELS "fast;full;requirements")
add_test(NAME plan_benchmark COMMAND town_tests --test-suite=benchmark --duration)
set_tests_properties(plan_benchmark PROPERTIES LABELS "benchmark" RUN_SERIAL TRUE)

function(town_vulkan_runtime target)
  if(APPLE)
    set_target_properties(${target} PROPERTIES
      MACOSX_BUNDLE TRUE
      BUILD_WITH_INSTALL_RPATH TRUE
      INSTALL_RPATH "@executable_path/../Frameworks")
    target_compile_definitions(${target} PRIVATE TOWN_VULKAN_LOADER="@rpath/$<TARGET_SONAME_FILE_NAME:vulkan>")

    set(driver_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/kosmickrisp")
    set(bundle "$<TARGET_BUNDLE_CONTENT_DIR:${target}>")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
      "${driver_dir}/libvulkan_kosmickrisp.dylib"
      "${driver_dir}/kosmickrisp_icd.json"
      "${driver_dir}/LICENSE.txt")
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${bundle}/Frameworks" "${bundle}/Resources/vulkan/icd.d"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:vulkan>"
        "${bundle}/Frameworks/$<TARGET_SONAME_FILE_NAME:vulkan>"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${driver_dir}/libvulkan_kosmickrisp.dylib"
        "${bundle}/Frameworks/"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${driver_dir}/kosmickrisp_icd.json"
        "${bundle}/Resources/vulkan/icd.d/"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${driver_dir}/LICENSE.txt"
        "${bundle}/Resources/KosmicKrisp-LICENSE.txt"
      VERBATIM)
  else()
    target_compile_definitions(${target} PRIVATE TOWN_VULKAN_LOADER="$<TARGET_FILE_NAME:vulkan>")
  endif()
endfunction()

if(TARGET town_vulkan)
  add_executable(town src/main.cpp src/app_window.cpp src/renderer.cpp src/renderer_alpha.cpp src/renderer_objects.cpp src/renderer_skin.cpp src/renderer_lighting.cpp src/renderer_materials.cpp src/renderer_ocean.cpp src/renderer_clouds.cpp src/renderer_effects.cpp src/renderer_stream.cpp src/renderer_vegetation.cpp src/png.cpp src/speaker.cpp src/sounds.cpp)
  target_link_libraries(town PRIVATE townlib town_vulkan town_vulkan_shaders SDL3::SDL3-static imgui_vulkan stb)
  target_compile_definitions(town PRIVATE TOWN_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
  town_options(town)
  town_vulkan_runtime(town)
  if(APPLE)
    enable_language(OBJC)
    target_sources(town PRIVATE src/mac_shortcuts.m)
    target_link_libraries(town PRIVATE "-framework AppKit")
    add_executable(town_mac_shortcuts_test tests/mac_shortcuts.m src/mac_shortcuts.m)
    target_link_libraries(town_mac_shortcuts_test PRIVATE SDL3::SDL3-static "-framework AppKit")
    set_target_properties(town_mac_shortcuts_test PROPERTIES DISABLE_PRECOMPILE_HEADERS ON)
    town_options(town_mac_shortcuts_test)
    add_test(NAME mac_shortcuts COMMAND town_mac_shortcuts_test)
    set_tests_properties(mac_shortcuts PROPERTIES LABELS macos)
    set(town_shader_destination "$<TARGET_BUNDLE_CONTENT_DIR:town>/Resources/shaders")
  else()
    set(town_shader_destination "$<TARGET_FILE_DIR:town>/shaders")
  endif()
  # Shaders are loaded at runtime. Sync them at build time so an added include
  # never regenerates the CMake graph, and an edited shader never relinks town.
  add_custom_target(town_shader_assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "${town_shader_destination}"
    VERBATIM)
  add_dependencies(town town_shader_assets)
  if(APPLE)
    add_custom_command(TARGET town POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E create_symlink town.app/Contents/MacOS/town "$<TARGET_BUNDLE_DIR:town>/../town"
      VERBATIM)
  endif()
endif()

option(TOWN_GPU_TESTS "Build GPU regression checks" OFF)
if(TOWN_GPU_TESTS AND TARGET town_vulkan)
  add_executable(town_vulkan_window_test tests/vulkan_window.cpp tests/vulkan_transitions.cpp)
  target_link_libraries(town_vulkan_window_test PRIVATE town_vulkan town_vulkan_shaders SDL3::SDL3-static imgui_vulkan)
  town_vulkan_runtime(town_vulkan_window_test)
  target_compile_definitions(town_vulkan_window_test PRIVATE TOWN_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders")
  town_options(town_vulkan_window_test)
  add_test(NAME vulkan_window COMMAND town_vulkan_window_test)
  add_test(NAME vulkan_transitions COMMAND town_vulkan_window_test --transitions)
  add_test(NAME vulkan_window_scaled COMMAND town_vulkan_window_test --scaled)
  set_tests_properties(vulkan_window vulkan_window_scaled vulkan_transitions PROPERTIES LABELS gpu)
  add_test(NAME vulkan_offscreen
    COMMAND town --headless --play --short-draw-distance --shot "${CMAKE_CURRENT_BINARY_DIR}/offscreen.png")
  set_tests_properties(vulkan_offscreen PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 180)
  add_test(NAME vulkan_town_smoke
    COMMAND town --view megacity --shot "${CMAKE_CURRENT_BINARY_DIR}/vulkan-town-smoke.png")
  set_tests_properties(vulkan_town_smoke PROPERTIES LABELS gpu RUN_SERIAL TRUE TIMEOUT 120)

endif()
