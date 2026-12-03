// Surface material ids (pure, no GL): the layer of the baked material arrays (src/materials.cpp)
// a vertex samples. Each layer is a tileable kMaterialTile x kMaterialTile metre patch, and
// vertex uvs are in metres. The order must match the ids in shaders/bake_material.frag.
#pragma once

#include <cstdint>

enum class Material : std::uint32_t {
    Ground,  // terrain: grass, blended with Sand and Rock per pixel
    Asphalt,
    Concrete,
    Brick,
    Clapboard,  // white paint: tint with the vertex colour
    TrimPaint,  // white paint: tint with the vertex colour
    Shingles,
    CorrugatedSteel,
    StandingSeam,  // light grey paint: tint with the vertex colour
    Aluminum,
    Glass,
    Sand,  // terrain layers: shaders/terrain.glsl blends Ground, Sand and Rock
    Rock,
    Fence,  // painted wood: tint with the vertex colour; cut-out pattern in shaders/fence.glsl
    Hedge,
    Crop,  // rows of a field crop (furrows across uv.x): tint with the vertex colour
    Leaves,  // foliage: cut-out pattern in shaders/foliage.glsl (windowId), 0 = solid leaf mass
    Bark,    // trunks and branches: uv x round, y along
    Impostor,  // tree billboards: uv 0..1, windowId = impostor layer (src/impostors.hpp)
    CarPaint,  // white: the car instance tint colours it (gen/car.hpp); clear coat in pbr.frag
    Rubber,    // tyres, bumpers
    Skin,      // people (anim/human_mesh.hpp): tint with the vertex colour
    Cloth,     // fine knit: tint with the vertex colour
    Denim,     // twill: tint with the vertex colour
    Plaid,     // flannel checks in greys: tint with the vertex colour
    Paving,    // sidewalk slabs: uv x across, y along the walk; slabs laid out in shaders/paving.glsl
    Kerb,      // granite kerb stones: uv x along the kerb, y up
    Sign,      // signs and plates: uv 0..1 over the face, windowId kind and seed (shaders/sign.glsl)
    Lamp,      // a lamp's lens: tint with the vertex colour (lit at night)
    CarGlass,  // a car's windows near by: glass covering half of each pixel's samples (pbr.frag)
    DirtTrack, // compacted earth and embedded gravel on farm tracks
    FloorBoards, // hardwood planks with staggered ends
    FloorTile,   // grouted ceramic tiles
    LakeWater,   // inland water, shaded directly rather than sampling a baked material
    Count
};

constexpr int kMaterialCount = static_cast<int>(Material::Count);
constexpr float kMaterialTile = 2.0f;  // metres per texture repeat; kMaterialTile in common.glsl
