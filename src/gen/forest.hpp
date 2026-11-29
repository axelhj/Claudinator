// Forest (pure, thread-safe): groves round the neighbourhoods and the wild land off the farms,
// none on the beach, bare rock, crop fields, farmyards, roads or plots. Groves spread from a
// neighbourhood's border both ways (out to kGroveReach, at most kGroveInto into it) as blobs of
// a noise field, full in the middle and ragged at the edge, with gaps between, so no ring
// shows; in farmland only on pasture. Trees stand on a jittered
// kForestPitch grid in world space, each grid square owned by the cell it lies in, so cells
// agree at their borders. Palms and live oaks near the coast, pines up the mountains, mixed
// patches (broadleaf, live oak, pine) elsewhere. Stands (70 m Voronoi cells) are mostly one
// species and one age (young ones small trees, old ones big). Near the camera (LOD 0) an
// understorey of saplings and bushes grows under them, and shrubs fill the groves' edges.
#pragma once

#include "gen/plants.hpp"
#include "grid.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kForestPitch = 8.0;  // m; divides the cell size
inline constexpr float kAncientShare = 0.15f;  // of rural cells that try for an ancient tree
inline constexpr double kGroveReach = 160.0, kGroveInto = 70.0;  // m from a neighbourhood's border

// Chance in [0, 1] that a forest tree stands at p (roads, plots and buildings not counted).
float forestDensity(const town::Plan& plan, glm::dvec2 p);
// The cell's forest trees (and understorey bushes at LOD 0).
void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
// Far away (cell LOD 2, where no trees are drawn): the forest as one leafy shell, a 16 m grid
// kCanopyHeight above the ground where the forest is dense, sinking below the ground at its
// edges. Cell-local vertices, appended to `out`.
inline constexpr float kCanopyHeight = 11.0f;
void addCanopy(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod);
// Heath (wild.hpp) on the ground: heather's brown-purple over the grass, as a vertex tint.
inline constexpr glm::vec3 kHeathTint{0.8f, 0.6f, 0.68f};  // dull purple-brown: never pink
// Tints the cell's Ground vertices from `first` on (cell-local) by the heath there.
void tintHeath(std::vector<Vertex>& v, std::size_t first, const town::Plan& plan, grid::CellCoord cell);

}  // namespace gen
