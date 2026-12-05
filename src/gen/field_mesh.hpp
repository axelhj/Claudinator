// Crop fields of a cell (pure). Every field of a farm that is not pasture becomes a polygon
// inset kFieldMargin from its field-grid edges (grass margins between fields, where the field
// fences stand), kept only if it lies wholly in its farm's farmland, off the main roads. It is
// draped exactly on the cell's terrain triangles at the LOD (clipped to each one, heights and
// normals interpolated as the terrain's), a few cm above, so its borders are crisp lines at any
// distance. Material::Crop rows run along the field (uv.x across them, metres); the vertex
// colour is the crop's. Fields a farm track crosses are left as grass. Up close the crops
// stand on the rows as plants (addCropPlants).
#pragma once

#include "gen/plants.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <functional>
#include <vector>

namespace gen {

inline constexpr double kFieldMargin = 2.5;  // m of grass inside every field edge
inline constexpr double kCropRow = 2.0 / 3.0;  // m between rows (3 per material tile, bake_material.frag)

struct CropField {
    std::vector<glm::dvec2> poly;  // world, convex
    glm::dvec2 along, across;      // the rows run along; rows at dot(p - site, across) = k kCropRow
    glm::dvec2 site;
    town::Crop crop;
    std::uint64_t seed;
};
// Every crop field reaching into the cell (not pasture).
void forEachField(const town::Plan& plan, grid::CellCoord cell, const std::function<void(const CropField&)>& fn);

struct TerrainSurface;
void addFields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface);
// The farm tracks (town::Track) through the cell, draped the same way: dirt wheel ruts.
void addTracks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface);
// The crop plants on the rows (LOD 0 only, drawn within kGrassFar like grass): greens a head
// every 0.55 m on each row, wheat and hay clumps of stalks (hay shorter) over two rows.
// None on the roads through the cell (`roads`).
void addCropPlants(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                   const std::vector<const town::Road*>& roads);

}  // namespace gen
