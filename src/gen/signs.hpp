                                                                                             
                                                                                         
                                                                                             
                                                                                      
                                                                            
#pragma once

#include "gen/cell.hpp"
#include "mesh.hpp"

#include <cstdint>
#include <vector>

namespace gen {

inline constexpr double kSignSpacing = 140.0;                                 
inline constexpr float kSignPostHalfWidth = 0.03f;
inline constexpr float kSignHeight = 2.1f;                                                 
inline constexpr std::uint32_t kTextSign = 2, kSymbolSign = 3;                    

struct SignSpot {
    glm::dvec2 pos;              
    glm::dvec2 face;                                 
    double base = 0.0;                                                                      
    double ground = 0.0;                 
    std::uint32_t kind = kTextSign, seed = 0;
    float panelHeight() const { return kind == kTextSign ? 0.75f : 0.6f; }
    float postBottom() const;
    float postTop() const { return float(base) + kSignHeight + panelHeight(); }
};

std::vector<SignSpot> signSpots(const town::Plan& plan, grid::CellCoord cell);
                                                                             
void addSigns(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod);

}                  
