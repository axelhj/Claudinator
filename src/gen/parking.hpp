                                                                                          
                                                                                    
                                                                                              
                                                                                       
                                                                                 
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "rng.hpp"

#include <vector>

namespace gen {

inline constexpr double kKerbSlot = 6.5;                                       
inline constexpr double kJunctionClear = 10.0;                                              

std::vector<Plant> parkCars(const town::Plan& plan, grid::CellCoord cell,
                            const std::vector<Placement>& buildings);
                                                                                            
                                                                                     
void dropCarsInTrees(std::vector<Plant>& cars, const std::vector<Plant>& plants);

                                                                                      
// Supercars appear only at the two explicit spawn sites below.
inline constexpr float kCoastalV8Share = .11f, kEstateV8Share = .30f;
inline bool coastalTraffic(double shore) { return shore>=0. && shore<=1000.; }
inline bool estateDrive(const Placement& b) {
    return b.type==BuildingType::Villa && b.drive.width>0 && b.lot.size().x>=34.f && b.lot.size().y>=34.f;
}
Model pickModel(Rng& r, bool work, float supercarShare = 0.f);
Model pickTrafficModel(Rng& r, bool coast);
glm::vec3 pickPaint(Rng& r, Model m);                             

}                  
