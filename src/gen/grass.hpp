                                                                                              
                                                                                         
                                                                                               
                                                                                               
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kGrassPitch = 0.8;                                                   

// Keep the exact middle layer after the two outer layers sink. Its six
// indices still address the same roots, UVs and pattern as the close mesh.
inline constexpr glm::vec2 kGrassCentreFade{63.f, 88.f};
inline constexpr bool plantedGrass(Model m) { return m == Model::GrassA || m == Model::GrassB; }
struct GrassIndices { std::uint32_t first, count; };
inline constexpr GrassIndices grassIndices(float nearest) {
    return nearest >= kGrassCentreFade.y ? GrassIndices{0,0} :
           nearest >= kGrassFar ? GrassIndices{6,6} : GrassIndices{0,18};
}

struct CropField;
void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings,
              const std::vector<CropField>* planted = nullptr);

}                  
