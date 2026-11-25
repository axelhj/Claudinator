// Terrain mesh of one cell (pure, thread-safe). A regular grid of Island::ground heights,
// 8 / 16 / 32 m apart at LOD 0 / 1 / 2, so neighbouring cells of one LOD share their edge
// vertices exactly. Skirts hang from every cell edge to hide the cracks where neighbours have
// different LODs. Everything is Material::Ground: the terrain shader (shaders/terrain.glsl)
// blends grass, sand and rock per pixel from height, slope and noise. uv.x is not a texture
// coordinate here but the slope at 4 m scale (1 - normal.y), so coarse LODs keep their rock.
#pragma once

#include "grid.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <functional>
#include <vector>

namespace gen {

// Cells whose ground is all deeper than this under the sea get no terrain (water hides it).
inline constexpr double kTerrainSkipDepth = 30.0;
int terrainQuads(int lod);    // quads per cell side: 32, 16, 8
float skirtDepth(int lod);    // metres the edge skirts hang down

// A crop on the ground at a world xz: rgb albedo and how much it replaces the grass (0..1).
// Passed to the shader as the vertex colour and uv.y.
using CropFn = std::function<glm::vec4(glm::dvec2)>;

// Appends the cell's terrain (cell-local xz, absolute y) to `out`.
void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CropFn& crop = {});

}  // namespace gen
