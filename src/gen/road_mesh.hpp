// Road meshes of one cell (pure, thread-safe). Every road is cut into 8 m pieces along its
// length; a cell owns the pieces whose middle lies in it (and the street-grid junctions and
// polyline bends inside it), so neighbouring cells meet exactly. Coarser LODs merge a cell's
// owned pieces into 16 / 32 m ones and drop the small parts.
// Heights: roadHeight() is the highest ground within 4 m plus a little, so the road surface
// never dips under the terrain; outer edges hang a skirt down into the ground.
// Streets: asphalt carriageway, raised concrete sidewalks with kerbs (LOD0-1) mitred at bends,
// rounded kerb corners at junctions (road_corner.cpp), dashed centre lines downtown. Ring road and arterials:
// asphalt ribbons with round joints, yellow centre and white edge lines, drawn a few
// centimetres above streets where they meet.
#pragma once

#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <vector>

namespace gen {

inline constexpr double kRoadPiece = 8.0;     // m, the ownership lattice along each road
inline constexpr float kKerbHeight = 0.15f;   // sidewalk above the carriageway

double roadHeight(const terrain::Island& island, glm::dvec2 p);
// The highway's surface at arc length s, point p (on viaduct v), as the LOD 0 mesh has it.
double deckHeight(const terrain::Island& island, const town::Viaduct& v, double s, glm::dvec2 p);

// Appends the roads the cell owns (cell-local xz, absolute y) to `out`.
void addRoads(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);

}  // namespace gen
