                                                                                          
                                                                                              
                                                                                            
                                                                                            
                                                                                           
                                                                                     
                                                      
                                                             
                                                                                      
                                                                                    
                                                                                             
                                                                                      
                                                                               
                                                                                        
                                                                                              
                         
                                                                                             
                                                           
#pragma once

#include "airfields.hpp"
#include "grid.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace town {

inline constexpr int kRailAngles = 40;
inline constexpr double kRailInland = 1500.0, kRailDetour = 5000.0;
inline constexpr double kRailStep = 20.0;                                  
inline constexpr double kRailTrack = 2.25;                                            
inline constexpr double kRailHalf = 6.5;                                                     
inline constexpr double kRailBank = 1.2;                          
inline constexpr double kRailGrade = 0.035;             
inline constexpr double kRailRouteSlope = 0.06;                                     
inline constexpr double kRailClear = 7.5;                                                      
inline constexpr double kRailBridge = 12.0;                                
inline constexpr double kRailDeepest = 22.0;                                                             
inline constexpr double kRailFloor = 0.8;                                                     
inline constexpr float kPlatformUp = 0.76f;                        
inline constexpr double kPlatformIn = kRailTrack + 1.65, kPlatformOut = kRailTrack + 6.0;
inline constexpr double kPlatform = 220.0;            
inline constexpr double kRailVillage = 1500.0, kRailApart = 4000.0;                        

struct RailStation {
    double s = 0.0;                                     
    int town = 0;                         
    int side = 1;                                                                                          
};

struct RailPlatform {
    glm::dvec3 machine;                       
    glm::dvec3 arrival;                                     
    glm::dvec2 right;                                               
};

struct Railway {
    std::vector<glm::dvec2> pts;                                                       
    std::vector<float> height;                                           
    std::vector<float> ground;                                       
    std::vector<std::uint8_t> bridge;                                                                         
    std::vector<std::uint8_t> tunnel;                                 
    std::vector<RailStation> stations;          
    double step = kRailStep;                                                                
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> index;                     

    bool empty() const { return pts.size() < 3; }
    double length() const { return step * double(pts.size()); }
    std::size_t next(std::size_t i) const { return i + 1 == pts.size() ? 0 : i + 1; }
    double wrap(double s) const;                                    
    glm::dvec2 at(double s) const;                                            
    glm::dvec2 dir(double s) const;                            
    glm::dvec2 normalAt(std::size_t i) const;                                                             
    glm::dvec2 normal(double s) const;                                                                                           
    glm::dvec2 track(double s, int side) const { return at(s) + normal(s) * (side * kRailTrack); }                                
    RailPlatform platform(const RailStation& station, int side) const;
    int mainStation(const std::vector<Town>& towns) const;
    double heightAt(double s) const;                                 
    bool bridgeAt(double s) const { return !empty() && bridge[std::size_t(wrap(s) / step)] != 0; }
                                                                                         
    const std::vector<std::uint32_t>& segmentsIn(grid::CellCoord c) const;
                                                                                 
    double distance(glm::dvec2 p, double within = 60.0) const;
                                                                         
    double arcNear(glm::dvec2 p, double within = 60.0) const;
};
inline constexpr double kRailIndexReach = 64.0;

                                                                                          
void gradeRailway(Railway& rail, const terrain::Island& island, const RoadNet& roads);
terrain::Cut railCut(const Railway& rail);

Railway buildRailway(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                     const std::vector<Town>& towns, const std::vector<Airfield>& airfields,
                     const RoadNet& roads);

}                   
