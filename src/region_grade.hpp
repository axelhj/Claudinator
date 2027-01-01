#pragma once

#include "neighbourhood.hpp"

namespace town::grade {

// Region classification and canopy placement both use the same height
// before road cuts and the same two 6 m probes. Carry a measured sample
// through both decisions when surveying a tree, otherwise sample lazily.
struct Sample {
    double height,slope;
};

inline double slope(const terrain::Island& land,glm::dvec2 p,double height) {
    const glm::dvec2 rise(land.groundBeforeRoadCuts(p+glm::dvec2(6.,0.))-height,
                           land.groundBeforeRoadCuts(p+glm::dvec2(0.,6.))-height);
    return glm::length(rise)/6.;
}

inline Sample measure(const terrain::Island& land,glm::dvec2 p) {
    const auto h=land.groundBeforeRoadCuts(p);
    return {h,slope(land,p,h)};
}

inline Region classify(const terrain::Island& land,glm::dvec2 p,Region r,const Sample* measured=nullptr) {
    if (r.green) return r;
    // A flat continental shelf can sit several hundred metres above
    // sea level. The land survey already excludes local mountain relief.
    const double maxFieldHeight=land.regional() ? 740. : 160.;
    const double height=measured ? measured->height : land.groundBeforeRoadCuts(p);
    if (r.hood<0 && height>maxFieldHeight) r.green=true;
    else if ((measured ? measured->slope : slope(land,p,height))>kMaxBuildSlope) r.green=true;
    return r;
}

}
