                                                                                          
                                                                                             
                                                                                          
                                                                 
                                                                                            
                                                                                             
#pragma once

#include "grid.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <cstddef>
#include <vector>

namespace gen {

                                                                                            
inline constexpr double kTerrainSkipDepth = 30.0;
inline constexpr double kTerrainEdgePitch = 8.0;
int terrainQuads(int lod);                                     
float skirtDepth(int lod);                                       

                                                                         
                                   
struct TerrainSurface {
    TerrainSurface(const std::vector<Vertex>& mesh, int n, double size) : vertices(mesh), n(n), step(size / n) {}
    const std::vector<Vertex>& vertices;
    int n;
    double step;
    std::vector<std::size_t> quadOffsets;
};

class CityGround;
                                                                                        
void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CityGround* city = nullptr, TerrainSurface* surface = nullptr);
                                                                                               
                                                                                                
                                                       
void addTerrainPatch(std::vector<Vertex>& out, const terrain::Island& island, glm::dvec2 origin, double size,
                     int n, float skirt, double fine, const CityGround* city = nullptr, bool stitchCells = false,
                     TerrainSurface* surface = nullptr, int edgeStride = 1);

}                  
