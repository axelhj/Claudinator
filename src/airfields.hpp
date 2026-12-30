                                                                                
                                                                                        
#pragma once

#include "hub_layout.hpp"
#include "neighbourhood.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town {

                                                                                          
                                                                               
inline constexpr double kApronHalf = 120.0, kApronDepth = 130.0, kGateU = 70.0;
                                                                                                       
inline constexpr double kPadEnd = 60.0, kPadSide = 25.0, kPadBack = 15.0;
inline constexpr double kStripLength = 1200.0, kStripWidth = 30.0;                          
inline constexpr double kBaseLength = 2400.0, kBaseWidth = 45.0;                           
inline constexpr double kHubLength = 4400., kHubWidth = 60.;
inline constexpr double kStripFrom = 4000.0, kStripTo = 12000.0;                             
inline constexpr int kRegionalBases = 3, kMilitaryBases = kRegionalBases + 2, kExtraCivilianStrips = 8;
inline constexpr double kBaseFrom = 3000.0, kBaseTo = 9000.0;                                      
inline constexpr double kNearFrom = 2500.0, kNearTo = 8000.0;                                       
inline constexpr unsigned kCityStrip = 60, kTownStrip = 30;                                       

struct Airfield {
    glm::dvec2 centre{0.0};                                
    glm::dvec2 along{1.0, 0.0};                               
    glm::dvec2 side{0.0, 1.0};                                           
    double length = kStripLength, width = kStripWidth;
    double height = 0.0;                                  
    bool military = false;
    bool businessJet = false;
    int town = 0;                                                                      

    glm::dvec2 at(double u, double v) const { return centre + along * u + side * v; }
    glm::dvec2 local(glm::dvec2 p) const { return {glm::dot(p - centre, along), glm::dot(p - centre, side)}; }
    bool widebodyAirport() const { return !military && length >= 4000.; }
    double apronHalf() const { return widebodyAirport() ? 320. : kApronHalf; }
    double apronDepth() const { return widebodyAirport() ? 210. : kApronDepth; }
    double apronFrom() const { return width * 0.5; }
    double apronTo() const { return apronFrom() + apronDepth(); }
    // Civilian hangars have a short rear service lane within the existing
    // level pad. Share its exact extent with the tarmac and vegetation.
    hub::Rect serviceLane() const { return {-kApronHalf+2.,-kApronHalf+66.,apronTo(),apronTo()+5.}; }
    glm::dvec2 gate() const { return at(kGateU, apronTo() - 6.0); }                          
    glm::dvec2 accessEnd() const { return at(kGateU + 220.0, apronTo() + 450.0); }
    double padFront() const { return widebodyAirport() ? hub::front : -width*.5-kPadSide; }
    terrain::Pad pad() const;
    terrain::Pad crossPad() const;
    bool onCrossPad(glm::dvec2 q, double margin = 0.) const {
        return widebodyAirport() && q.x>=hub::left-margin && q.x<=hub::right+margin &&
               std::abs(q.y)<=hub::halfLength+kPadEnd+margin;
    }
                                    
    bool covers(glm::dvec2 p, double margin = 0.0) const;
                                                              
    bool paved(glm::dvec2 p, double margin = 0.0) const {
        const glm::dvec2 q = local(p);
        return (std::abs(q.x) <= length * 0.5 + margin && std::abs(q.y) <= width * 0.5 + margin) ||
               (std::abs(q.x) <= apronHalf() + margin && q.y >= apronFrom() - margin && q.y <= apronTo() + margin) ||
               (!military && serviceLane().contains(q,margin)) ||
               (widebodyAirport() && std::abs(q.x)<=length*.5+margin &&
                std::abs(q.y)<=hub::halfLength+margin && hub::paved(q,margin));
    }
};

                                                                                          
                                         
                              
inline bool largeAirport(const Airfield& field) {
    return !field.military && field.length > kStripLength;
}

std::vector<Airfield> placeAirfields(terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                                     const std::vector<Town>& towns, bool home = true);
std::vector<Airfield> placeContinentalAirfields(terrain::Island& island, grid::Bounds bounds, bool scatteredIslands = false);

}                   
