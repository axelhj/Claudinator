// Surface material ids (pure, no GL): the layer of the baked material arrays (src/materials.cpp)
// a vertex samples. Each layer is a tileable kMaterialTile x kMaterialTile metre patch, and
// vertex uvs are in metres. The order must match the ids in shaders/bake_material.frag.
#pragma once

#include <cstdint>

enum class Material : std::uint32_t {
    Ground,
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
    Count
};

constexpr int kMaterialCount = static_cast<int>(Material::Count);
constexpr float kMaterialTile = 2.0f;  // metres per texture repeat; kMaterialTile in common.glsl
