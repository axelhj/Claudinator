#pragma once

#include "gen/building.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace gen {

                                                                                              
                                                                                                  
                                                              
struct Approach {
    glm::vec3 start{0}; // Top of the flight in building coordinates.
    int count = 0;
    float rise = 0;
    LocalBox step(int i) const {
        const float y = start.y - i*rise;
        return {{start.x-.76f,start.y-count*rise-.32f,start.z+i*.3f},
                {start.x+.76f,y,start.z+(i+1)*.3f}};
    }
};

struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;                                                                       
    Footprint footprint;                                            
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    std::uint64_t seed = 0;
    float base = 0.0f, footing = 0.0f;
    Approach entry{};
    int plot = -1;                                                     
};

}                  
