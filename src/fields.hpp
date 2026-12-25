                                                                                            
                                                                                               
                                                                                                 
                                                                                            
                                                            
#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace terrain { class Island; }

namespace town {

inline constexpr double kFarmPitch = 600.0;

enum class Crop : std::uint8_t { Pasture, Wheat, Ploughed, Hay, Greens };

struct Farm {
    int i = 0, j = 0;                       
    glm::dvec2 site{0.0}, u{1.0, 0.0}, v{0.0, 1.0};
    glm::dvec2 field{120.0};                             
    bool stone = false;                                                    
    bool contour = false, riverside = false;
    bool surveyed() const { return std::max(field.x,field.y) < 100. && seed % 4 != 0; }
    double curvature = 0.0;
    std::uint64_t seed = 0;

                                                                                          
                                              
    double bend(double row) const {
        const double phase = double(seed & 255) * (6.283185307179586 / 256.0);
        return curvature * (std::sin(phase + 1.24 * (row - 0.5)) - std::sin(phase));
    }
    glm::dvec2 local(glm::dvec2 p) const {
        const double row = glm::dot(p - site, v) / field.y + 0.5;
        return {glm::dot(p - site, u) / field.x + 0.5 - bend(row), row};
    }
    glm::dvec2 pos(double a, double b) const {
        return site + u * ((a - 0.5 + bend(b)) * field.x) + v * ((b - 0.5) * field.y);
    }
    glm::dvec2 nucleus(glm::ivec2 id) const;
    glm::ivec2 fieldOf(glm::dvec2 p) const;
    std::vector<glm::dvec2> parcel(glm::ivec2 id) const;
    bool contains(glm::ivec2 id, glm::dvec2 p) const;
    bool operator==(const Farm& o) const { return i == o.i && j == o.j; }
};

bool insideParcel(const std::vector<glm::dvec2>& rim, glm::dvec2 p);
Farm farm(std::uint64_t seed, int i, int j);
Farm farmAt(std::uint64_t seed, glm::dvec2 p);                                   
Farm farm(const terrain::Island& land, int i, int j);
Farm farmAt(const terrain::Island& land, glm::dvec2 p);
Crop cropOf(const Farm& f, glm::ivec2 field);
glm::vec3 cropColour(Crop c);                                             

}                   
