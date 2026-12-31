                                                                                              
                                                                                   
                                                                                              
                                                                                              
                                                                                              
                                                                                             
                                                                                       
                                                                                            
                                                                
                                                                                             
                                                                                               
                                                                                                                              
                                                               
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace town {

inline constexpr int kCities = 6, kTowns = 10, kVillages = 80;                    
inline constexpr int kIslandCities = 3, kIslandVillages = 18;                         
inline constexpr double kCityMin = 15000.0, kCitySpacing = 6000.0;
inline constexpr double kCityReach = 340.0, kCityCore = 290.0;                                     
                                                                                             
                                                                                          
                                                                               
inline constexpr unsigned kTwinChance = 60;
inline constexpr double kTwinSpacing = 1350.0;
                                                                                              
                                                
inline constexpr double kBridgeLand = 900.0, kBridgeLead = 300.0;
inline constexpr double kTownMin = 4500.0, kTownMax = 13000.0, kTownSpacing = 3500.0;
inline constexpr double kVillageSpacing = 3000.0;                                       
inline constexpr double kCountryWidth = 8.0;                                     

inline constexpr double kRegionalRoadReach = 16000.0;

struct Town {
    glm::dvec2 centre{0.0};
    int firstHood = 0, hoods = 0;                                                       
    int linkedTo = -1;                                                                      
    bool far = false;                                     
    glm::dvec2 villageEntry{0.0};
    bool continental = false;
    bool village = false;                                                              
    bool city = false;                                                      
    int population = 0;                                                             
    bool twin = false;                                                                  
                                                                                              
    bool bridged = false;
    glm::dvec2 bridgeA{0.0}, bridgeB{0.0};
    std::optional<glm::dvec2> riverCentre{};
    std::vector<glm::dvec2> route;                                                                           
};

                                                                                           
std::vector<Town> placeTowns(const terrain::Island& island, std::vector<Neighbourhood>& hoods, int metroPopulation = 0);

}                   
