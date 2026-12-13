#pragma once

#include "gen/building.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace gen {

                                                                                              
                                                                                                  
                                                              
struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;                                                                       
    Footprint footprint;                                            
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    std::uint64_t seed = 0;
    float base = 0.0f, footing = 0.0f;
    int plot = -1;                                                     
};

}                  
