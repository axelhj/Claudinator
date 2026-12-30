                                                                                           
                                                                                                                                 
                                                                                        
                                                                                                
                                                                                              
                                               
                                                                                               
                                                                                                
                                                                                       
                                                                                               
                                                                                            
                                                                                              
                                                    
#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town {

inline constexpr double kHoodSpacing = 600.0;                                              
inline constexpr double kDowntownSpacing = 820.0;                                                 
inline constexpr double kGreenbelt = 22.0;                                      
inline constexpr double kMaxBuildSlope = 0.18;
inline constexpr double kBeachBelt = 60.0;                                              
inline constexpr double kDowntownReach = 380.0;                                             
inline constexpr double kRingMinRadius = 330.0, kRingMaxRadius = 650.0;
inline constexpr double kRingArc0 = 45.0, kRingArc1 = 315.0;                                     
inline constexpr double kPastRing = 100.0;                                            
inline constexpr double kRingClear = 80.0;                                                        
inline constexpr double kSuburbOut = 190.0;                                                     
inline constexpr double kSuburbReach = 250.0;                             
inline constexpr double kSuburbSpacing = 380.0;                                       
inline constexpr int kCentres = 3;
inline constexpr double kCentreReach = 135.0;                                               
inline constexpr double kCentreFringe = 35.0;                                                 
inline constexpr double kCentreStreet = 11.0;                                               

enum class PublicSite : std::uint8_t { None, Plaza, Garden, Paseo, Arena, Mall };

struct Neighbourhood {
    glm::dvec2 centre{0.0};
    grid::Zone zone = grid::Zone::Residential;                
    double angle = 0.0;                                                   
    double reach = 400.0;                                             
    float density = 0.85f;                           
    bool suburb = false;                                                       
    double centreReach = 0.0;                                                
    int town = 0;                                                        
    bool village = false;                                                         
    bool dense = false;                                                                           
    bool mediterranean = false;
    bool oldTown = false, avenue = false;
    PublicSite site = PublicSite::None;
    bool seaside = false;
    bool archipelago = false;
    std::uint8_t districtGroup = 0; // Joined street plan inside one layout tile.
    std::uint8_t polygonSides = 0;  // A convex perimeter and its local streets.
    bool borough = false;           // Long city grid with broad frontages.
    bool sharesGrid(const Neighbourhood& h) const {
        return districtGroup!=0 && districtGroup==h.districtGroup;
    }
    bool inCentre(glm::dvec2 p, double fringe = 0.0) const {
        return centreReach > 0.0 && glm::length(p - centre) < centreReach + fringe;
    }
    glm::dvec2 u() const { return {std::cos(angle), std::sin(angle)}; }
    glm::dvec2 v() const { return {-std::sin(angle), std::cos(angle)}; }
};

                                                                                              
                                                                                                
                                                                                            
                                                                                      
double ringRadius(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  double deg);
                                                                            
double ringDegrees(const terrain::Island& island, glm::dvec2 p);

                                                                                   
std::vector<Neighbourhood> placeNeighbourhoods(const terrain::Island& island);

struct Region {
    int hood = -1;                                                           
    double edge = 0.0;                                                               
    bool green = false;                                                              
};

                                                                          
Region hoodAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
              glm::dvec2 p);
                                                                  
Region regionAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                glm::dvec2 p);
double slopeAt(const terrain::Island& island, glm::dvec2 p);
                                                                               
inline bool cityAt(const std::vector<Neighbourhood>& hoods, const Region& r, glm::dvec2 p) {
    if (r.hood < 0 || r.green) return false;
    const Neighbourhood& h = hoods[std::size_t(r.hood)];
    return h.zone == grid::Zone::Downtown || h.inCentre(p, kCentreFringe);
}

}                   
