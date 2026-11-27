// Crop fields of a cell (pure). Every field of a farm that is not pasture becomes a polygon
// inset kFieldMargin from its field-grid edges (grass margins between fields, where the field
// fences stand), kept only if it lies wholly in its farm's farmland, off the main roads. It is
// draped exactly on the cell's terrain triangles at the LOD (clipped to each one, heights and
// normals interpolated as the terrain's), a few cm above, so its borders are crisp lines at any
// distance. Material::Crop rows run along the field (uv.x across them, metres); the vertex
// colour is the crop's. Fields a farm track crosses are left as grass.
#pragma once

#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

inline constexpr double kFieldMargin = 2.5;  // m of grass inside every field edge

void addFields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
// The farm tracks (town::Track) through the cell, draped the same way: dirt wheel ruts.
void addTracks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
