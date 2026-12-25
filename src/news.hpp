                                                                                             
                                                                                              
                                                                                               
                                                                                             
                                                                     
#pragma once

#include "plots.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace town {

struct Station {
    static constexpr double kHeight = 8.4;                                  
    int plot = -1;
    glm::dvec2 centre{0.0}, front{0.0, 1.0};                               
    double halfW = 8.0, halfD = 8.0;                                                          
    double base = 0.0;                                                        
    glm::dvec2 right() const { return {front.y, -front.x}; }
    glm::dvec2 at(double x, double y) const { return centre + right() * x + front * y; }                   
    double roof() const { return base + kHeight; }
    glm::dvec2 pad() const { return at(0.0, -0.5); }                                           
    glm::dvec2 hut() const { return at(halfW - 2.0, -halfD + 2.0); }                             
    glm::vec3 door() const {                                                   
        const glm::dvec2 p = at(0.0, halfD + 1.0);
        return {float(p.x), float(base), float(p.y)};
    }
    glm::vec3 exit() const {                                                    
        const glm::dvec2 p = at(halfW - 2.0, -halfD + 4.6);
        return {float(p.x), float(roof()), float(p.y)};
    }
};

std::vector<Station> reserveStudios(const terrain::Island&, std::vector<Plot>&);
std::optional<Station> placeStation(const terrain::Island& island, const std::vector<Plot>& plots);

}                   
