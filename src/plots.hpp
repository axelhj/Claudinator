                                                                                             
                                                                                                                                                         
                                                                                               
                                                                                               
                                                                                                
                                                                                          
                                                                                              
                                                                                                
                                                                                             
                             
#pragma once

#include "neighbourhood.hpp"
#include "roads.hpp"
#include "parcel.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace town {

inline constexpr double kPlotGap = 0.5;                                       

enum class ParkingUse : std::uint8_t { None, Surface, Station, Garage };

struct Plot {
    enum : std::uint8_t { kSharedLeft = 1, kSharedRight = 2 };                                      
    glm::dvec2 centre{0.0};
    glm::dvec2 front{0.0, 1.0};                                             
    glm::dvec2 size{20.0};                                                              
    int hood = 0;
    grid::Zone zone = grid::Zone::Residential;
    std::uint64_t seed = 0;
    std::uint8_t shared = 0;
    bool square = false;                                                                     
    bool flex = false;                                                                 
    bool civic = false;                                                                          
    bool park = false;                                                                 
    bool tight = false;                                                               
    ParkingUse parking = ParkingUse::None;
    Outline outline{};
    float verge = .9f;
    PublicSite site = PublicSite::None;
    bool news = false;
    std::uint8_t rowFloors = 0; // A compact frontage added inside a town centre.
    bool cornerShop : 1 = false;
    bool compact : 1 = false; // Independent street address on a subdivided urban frontage.
                                                                                       
    glm::dvec2 right() const { return {front.y, -front.x}; }
    ParcelRing<double> boundary() const {
        auto r=outline.ring(-size*.5,size*.5);
        for (int i=0;i<r.count;++i) {
            auto& p=r.vertices[std::size_t(i)];
            p=centre+right()*p.x+front*p.y;
        }
        return r;
    }
    glm::dvec2 corner(int k) const {                                               
        const glm::dvec2 h = size * 0.5;
        const double sx = (k == 1 || k == 2) ? 1.0 : -1.0, sy = k >= 2 ? 1.0 : -1.0;
        return centre + right() * (sx * h.x) + front * (sy * h.y);
    }
};

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads, bool metro = false, std::span<const Plot> merged = {});

}                   
