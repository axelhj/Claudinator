                                                                                               
                                                                                                
                                                                                              
                                                                                            
                                                                                             
                                                                                              
                                                                                                   
#pragma once
#include "damage.hpp"
#include "street_block.hpp"

#include "gen/placement.hpp"
#include "gen/armoury_site.hpp"
#include "grid.hpp"
#include "plan.hpp"
#include "scene.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr int kLodCount = 3;                                            
inline constexpr float kMinPadGround = 1.8f;                                    
inline constexpr float kMaxPadDrop = 4.0f;                                                  

                                                                                     
                                                                                             
                                                                                               
                                    
inline constexpr double kLowFromCentre = 160.0;
// Only upland lake cells need an extra search for off-road homes.
inline constexpr double kBankReach = 52.;
inline bool lakeBorderCell(const town::Plan& plan, grid::CellCoord cell) {
    const auto& lake = plan.lake();
    if (!lake || plan.showcase() != town::Showcase::None) return false;
    const auto origin = grid::cellOrigin(cell);
    return glm::all(glm::greaterThan(origin+grid::kCellSize, lake->lo-kBankReach)) &&
           glm::all(glm::lessThan(origin, lake->hi+kBankReach));
}

bool lowDowntown(const town::Plan& plan, glm::dvec2 p);
std::vector<Placement> planCell(const town::Plan& plan, grid::CellCoord cell);
inline std::vector<Placement> planCell(std::uint64_t seed, grid::CellCoord cell) {
    return planCell(town::Plan(seed), cell);
}

                                                                                              
                                                                                    
std::vector<Vertex> generateCell(const town::Plan& plan, grid::CellCoord cell, int lod, const fire::Cell* damage = nullptr,
                                 std::vector<cull::Building>* blocks = nullptr, std::vector<glm::vec4>* lamps = nullptr,
                                 std::vector<armoury::Site>* counters = nullptr);
inline std::vector<Vertex> generateCell(std::uint64_t seed, grid::CellCoord cell, int lod) {
    return generateCell(town::Plan(seed), cell, lod);
}
                                                                                           
                                                                    
struct TerrainSurface;
void addCellBuildings(std::vector<Vertex>& v, const town::Plan& plan, grid::CellCoord cell, int lod,
                      bool simplified = false, bool skylineOnly = false, const TerrainSurface* surface = nullptr,
                      const fire::Cell* damage = nullptr, std::vector<cull::Building>* blocks = nullptr,
                      std::vector<armoury::Site>* counters = nullptr);

}                  
