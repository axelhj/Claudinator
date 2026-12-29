#pragma once

#include "rng.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace town {

// The original two landmasses have established streets, viaducts and
// parcel frontages. Preserve their alignment when expanding the network.
inline bool outerStreet(const terrain::Island& land,glm::dvec2 p) {
    return glm::distance(p,land.mainCentre())>1.4*land.mainlandRadius() &&
           glm::distance(p,land.farCentre())>1.5*terrain::kFarIslandRadius;
}

// Lengths in metres. The fraction is the share available for the turns,
// including entry and exit easements. The minimum radius limits individual
// bends even on the tightest of the sampled sections.
struct BendProfile {
    double region;
    glm::vec2 fraction;
    glm::dvec2 radius;
    double minimum;
    glm::dvec2 span;
    double maxOffsetRatio, maxOffset;
};

inline constexpr BendProfile kCountryBends{1700.,{.42f,.99f},{82.,246.},72.,{235.,485.},.164,120.};
inline constexpr BendProfile kMountainBends{1200.,{.72f,.99f},{46.,108.},38.,{144.,275.},.202,39.};
inline constexpr BendProfile kStreetBends{600.,{.35f,.88f},{100.,202.},85.,{126.,220.},.066,12.};
inline constexpr BendProfile kArterialBends{2100.,{.44f,.90f},{164.,395.},145.,{346.,625.},.117,42.};
inline constexpr BendProfile kMotorwayBends{2950.,{.30f,.84f},{740.,1800.},620.,{660.,1060.},.044,28.};
// Continental links are sampled every few hundred metres. Use longer
// sweeps so the bend is still defined by several centreline samples.
inline constexpr BendProfile kMetroBends{3500.,{.46f,.92f},{640.,1700.},530.,{1400.,2100.},.058,52.};
inline constexpr BendProfile kTrunkBends{5900.,{.35f,.95f},{3800.,9700.},3600.,{3270.,5350.},.033,112.};

// Choose the fraction devoted to linked turns independently from their
// sharpness. Each section is surveyed once. Within it, change the length,
// spacing, handedness and radius of each bend. The polynomial and its first
// two derivatives vanish at both ends, including at a change of survey.
struct Bend {
    double start, span, offset;
    double at(double distance) const {
        const double t=glm::clamp((distance-start)/span,0.,1.);
        const double q=4.*t*(1.-t);
        return offset*q*q*q;
    }
};

inline std::vector<Bend> bends(double length,Rng rng,const BendProfile& style=kCountryBends) {
    std::vector<Bend> result;
    if (!(length>0.)) return result;
    double sign=rng.chance(.5f) ? 1. : -1.;
    const int regions=std::max(1,int(std::round(length/style.region)));
    const double region=length/regions;
    for (int section=0;section<regions;++section) {
        const double fraction=rng.uniform(style.fraction.x,style.fraction.y);
        const double radius=glm::mix(style.radius.x,style.radius.y,double(rng.uniform()));
        const double typical=glm::clamp(2.6*radius,style.span.x,style.span.y);
        const int count=std::max(1,int(std::round(region*fraction/typical)));
        double remaining=region*fraction, gap=region-remaining;
        double pos=section*region;
        for (int i=count;i>0;--i) {
            const double space=gap/(i+1)*rng.uniform(.35f,1.65f);
            pos+=space;
            gap-=space;
            const double span=remaining/i*(i==1 ? 1. : rng.uniform(.73f,1.28f));
            remaining-=span;
            // At the apex curvature is 24*offset/span^2. Limit the
            // approach angle too, even on a particularly long bend.
            const double r=std::max(style.minimum,radius*rng.uniform(.64f,1.29f));
            const double amplitude=std::min({style.maxOffsetRatio*span,span*span/(24.*r),style.maxOffset});
            result.push_back({pos,span,sign*amplitude});
            pos+=span;
            if (rng.chance(.74f)) sign=-sign;
        }
    }
    return result;
}

inline double bendOffset(const std::vector<Bend>& turns,double distance) {
    const auto turn=std::lower_bound(turns.begin(),turns.end(),distance,[](const Bend& b,double s){
        return b.start+b.span<s;
    });
    return turn==turns.end() ? 0. : turn->at(distance);
}

}
