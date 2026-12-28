                                                                                            
                                                                                              
                                                                                               
                                                                                              
                                                                                                
                                                                                           
                                                                                          
                                               
#pragma once

#include "gen/plants.hpp"
#include "plan.hpp"
#include "scene.hpp"

#include <functional>
#include <vector>

namespace gen {

inline constexpr double kCropRow = 2.0 / 3.0;                                                             

struct CropField {
    std::vector<glm::dvec2> poly;                  
    glm::dvec2 along, across;                                                                       
    glm::dvec2 site;
    town::Crop crop;
    std::uint64_t seed;
    bool stone;
    glm::dvec2 centre;
};
                                                         
void forEachField(const town::Plan& plan, grid::CellCoord cell, const std::function<void(const CropField&)>& fn);

struct TerrainSurface;
void markFieldBackdrop(std::vector<Vertex>& ground, const town::Plan& plan, grid::CellCoord cell);
void addFields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface);
                                                                                        
void addTracks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface);
                                                                                             
                                                                                        
                                                
void addCropPlants(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                   const std::vector<const town::Road*>& roads,
                   std::vector<CropField>* planted = nullptr);

}                  
