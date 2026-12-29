                                                                                          
                                                                                             
                                                                                          
                                                                 
                                                                                            
                                                                                             
#pragma once

#include "grid.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <cstddef>
#include <vector>

namespace town { class Plan; }
namespace fire { struct Cell; }

namespace gen {

                                                                                            
inline constexpr double kTerrainSkipDepth = 30.0;
inline constexpr double kTerrainEdgePitch = 8.0;
int terrainQuads(int lod);
int cellTerrainQuads(const terrain::Island& island, grid::CellCoord cell, int lod);

// Use the same border interpolation for the ground mesh and grass roots.
// Only the mesh needs an extra row on each side for central differences.
struct GroundGrid {
    GroundGrid(const terrain::Island& island, glm::dvec2 origin, double step, int n, int edgeStride, int margin);
    double operator()(int i, int j) const { return heights[index(i, j)]; }
    double top;
private:
    std::size_t index(int i, int j) const { return std::size_t(j + border) * width + (i + border); }
    int border, width;
    std::vector<double> heights;
};
// Sparse samples for placements that need the near mesh before it is built.
// Keep the last quad so adjacent tyre contacts can share its four samples.
class TerrainProbe {
public:
    explicit TerrainProbe(const terrain::Island& land) : island(land) {}
    double height(glm::dvec2 world);
private:
    const terrain::Island& island;
    grid::CellCoord cell{};
    int n = 0, i = -1, j = -1;
    double a = 0, b = 0, c = 0, d = 0;
};

float skirtDepth(int lod);                                       

                                                                         
                                   
struct TerrainSurface {
    TerrainSurface(const std::vector<Vertex>& mesh, int n, double size) : vertices(mesh), n(n), step(size / n) {}
    const std::vector<Vertex>& vertices;
    int n;
    double step;
    std::vector<std::size_t> quadOffsets;
};

class CityGround;
void addCellTerrain(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                    const CityGround* city, TerrainSurface& surface, const fire::Cell* damage);
                                                                                        
void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CityGround* city = nullptr, TerrainSurface* surface = nullptr);
                                                                                               
                                                                                                
                                                       
void addTerrainPatch(std::vector<Vertex>& out, const terrain::Island& island, glm::dvec2 origin, double size,
                     int n, float skirt, double fine, const CityGround* city = nullptr, bool stitchCells = false,
                     TerrainSurface* surface = nullptr, int edgeStride = 1, bool mountain = false,
                     double farEdgePitch = 0.);

}                  
