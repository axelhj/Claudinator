// Terrain mesh of one cell (pure, thread-safe). A regular grid of Island::ground heights,
// 8 / 16 / 32 m apart at LOD 0 / 1 / 2, with a shared 8 m height profile at every cell edge.
// The nearest far meshes use that profile too. Skirts back the outer edges up. Everything
// is Material::Ground: the terrain shader (shaders/terrain.glsl)
// blends grass, sand and rock per pixel from height, slope and noise. uv.x is not a texture
// coordinate here but the slope at 4 m scale (1 - normal.y), so coarse LODs keep their rock.
#pragma once

#include "grid.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <cstddef>
#include <vector>

namespace gen {

// Cells whose ground is all deeper than this under the sea get no terrain (water hides it).
inline constexpr double kTerrainSkipDepth = 30.0;
inline constexpr double kTerrainEdgePitch = 8.0;
int terrainQuads(int lod);    // quads per cell side: 32, 16, 8
float skirtDepth(int lod);    // metres the edge skirts hang down

// The top triangles of each quad, indexed so adding overlays to the same
// vector can reallocate it safely.
struct TerrainSurface {
    TerrainSurface(const std::vector<Vertex>& mesh, int n, double size) : vertices(mesh), n(n), step(size / n) {}
    const std::vector<Vertex>& vertices;
    int n;
    double step;
    std::vector<std::size_t> quadOffsets;
};

class CityGround;
// Appends the cell's terrain (cell-local xz, absolute y) to `out`; uv.y = paved (city).
void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CityGround* city = nullptr, TerrainSurface* surface = nullptr);
// The same over any square: `size` m a side from `origin` (vertices relative to it), n quads a
// side, skirts `skirt` deep; uv.x the slope `fine` m across when fine > 0, else the grid's own.
// Far ground (World's far tiles) uses it with no city.
void addTerrainPatch(std::vector<Vertex>& out, const terrain::Island& island, glm::dvec2 origin, double size,
                     int n, float skirt, double fine, const CityGround* city = nullptr, bool stitchCells = false,
                     TerrainSurface* surface = nullptr);

}  // namespace gen
