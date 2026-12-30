#pragma once

#include "fields.hpp"
#include "terrain.hpp"

namespace town::farmWater {

// The main reservoir uses a triangular depth map. Its depth(p) query
// has no bank buffer, unlike the river, pond and stream reservations.
inline bool clear(const terrain::Island& land,glm::dvec2 p,double radius) {
    if (land.shore(p)<radius || land.reservesWater(p,radius)) return false;
    const auto& lake=land.inlandLake();
    if (!lake || glm::any(glm::lessThan(p+radius,lake->lo)) ||
                 glm::any(glm::greaterThan(p-radius,lake->hi))) return true;
    const int steps=std::max(1,int(std::ceil(radius/4.)));
    for (int j=-steps;j<=steps;++j) for (int i=-steps;i<=steps;++i) {
        const auto d=glm::dvec2(i,j)*(radius/steps);
        if (glm::length(d)<=radius+2. && lake->depth(p+d)>0.) return false;
    }
    return true;
}

inline bool yard(const terrain::Island& land,const Farm& farm) {
    // The barn reaches 28 m laterally and 15 m fore and aft. A 35 m
    // disc leaves three metres beyond the furthest rotated corner, and
    // covers the house, both driveways and the shared concrete apron.
    return clear(land,farm.site,35.);
}

inline bool span(const terrain::Island& land,glm::dvec2 a,glm::dvec2 b,double length,double half) {
    const auto middle=.5*(a+b);
    // Cover the entire swept width. Subdivide only near a bank, so a
    // dry lane following a river need not sacrifice its whole chord.
    if (length<=48. && clear(land,middle,.5*length+half+2.5)) return true;
    if (length<=3.) return false;
    return span(land,a,middle,.5*length,half) && span(land,middle,b,.5*length,half);
}

inline bool lane(const terrain::Island& land,glm::dvec2 a,glm::dvec2 b,double half) {
    return span(land,a,b,glm::distance(a,b),half);
}

}
