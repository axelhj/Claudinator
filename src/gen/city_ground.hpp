                                                                                               
                                                 
                                                                                               
                                                                                           
                                                    
#pragma once

#include "grid.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr float kParkShare = 0.07f;                      
inline constexpr double kPaveReach = 40.0;                               

inline constexpr bool pavedDistrict(town::District district) {
    return district == town::District::Downtown || district == town::District::Midtown ||
           district == town::District::InnerResidential || district == town::District::Commercial;
}

bool isPark(const town::Plot& plot);

                                                                                     
struct CornerGarden {
    glm::dvec2 at,front;
    std::uint64_t seed;
};

class CityGround {
public:
    CityGround(const town::Plan& plan, grid::CellCoord cell);
    float paved(glm::dvec2 p) const;
    bool pavedSquare(glm::dvec2 p,double margin=0.) const;
    bool parkPlot(glm::dvec2 p) const;
    const town::RoadView& roads() const { return roads_; }
    bool nearHighway() const { return highway_; }
    const std::vector<CornerGarden>& gardens() const { return gardens_; }

private:
    void plantCorners(glm::dvec2 origin);
    bool cornerClear(glm::dvec2 p) const;
    struct Shop {
        glm::dvec2 centre;
        glm::vec2 half;
        town::ParcelRing<float> lot;
    };
    float shopPaving(glm::dvec2 p) const;
    std::vector<Shop> shops_;
    std::vector<CornerGarden> gardens_;
    const town::Plan& plan_;
    town::RoadView roads_;
    std::vector<town::PlotView> plots_;
    std::vector<const town::Plot*> parks_, parking_, squares_;
    std::vector<const town::Road*> streets_;                          
    bool downtown_ = false, highway_ = false;
};

}                  
