                                                                                  
                                                                                             
                                                                                               
                                                                                             
                                                                                             
#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace terrain {

struct Cut {
    static constexpr double kReach = 64.0;                                       
    std::vector<glm::dvec2> pts;                            
    std::vector<float> floor;                                                        
    double half = 6.5, batter = 1.5;
    std::vector<float> widths;                                      
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> index;                     

    std::function<double(glm::dvec2, double)> deferred;
    bool empty() const { return !deferred && pts.size() < 3; }
    void buildIndex();
    double apply(glm::dvec2 p, double h) const;                               
};

}                      
