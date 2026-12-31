#pragma once

#include "continental_shelves.hpp"
#include "terrain_outer.hpp"
#include "noise.hpp"
#include "regions.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace terrain::outer::headlands {
using Point=glm::dvec2;
constexpr double edge=.5*town::kChartSpan;

// Describe a curving ridge running off a shelf toward a chart edge.
// All dimensions here are fractions of the chart's half-width. A broad
// head, a tapering spur and a narrow waist use the same distance field.
struct Cape {
    Point root,axis,side;
    double inverse,bend,base,neck,tip;
    double branch;

    explicit Cape(std::uint64_t salt) {
        Rng r(salt);
        const double across=r.uniform(-.57f,.57f);
        const double toward=std::clamp(across+r.uniform(-.84f,.84f),-.775,.775);
        root={r.uniform(.225f,.54f),across};
        axis=Point(r.uniform(.78f,.965f),toward)-root;
        inverse=1./glm::dot(axis,axis);
        side=Point(-axis.y,axis.x)*std::sqrt(inverse);
        bend=r.uniform(-.171f,.171f);
        base=r.uniform(.076f,.246f);
        tip=r.uniform(.053f,.184f);
        neck=r.uniform(-.084f,.089f);
        branch=r.chance(.62f) ? r.uniform(-.28f,.28f) : 0.;
        if (r.chance(.16f)) base=-1.;
    }

    double distance(Point p) const {
        if (base<0.) return -1.;
        const auto d=p-root;
        const double t=std::clamp(glm::dot(d,axis)*inverse,0.,1.);
        const double swell=4.*t*(1.-t);
        const auto off=d-axis*t;
        const double width=glm::mix(base,tip,t)+swell*neck;
        double coast=width-glm::length(off-side*(swell*bend));
        if (branch!=0.) {
            const auto v=d-axis*.46-side*bend;
            const auto delta=axis*.44+side*branch;
            const auto along=std::clamp(glm::dot(v,delta)/glm::dot(delta,delta),0.,1.);
            coast=std::max(coast,.78*tip-glm::length(v-along*delta));
        }
        return coast;
    }
};

struct Outline {
    std::uint64_t seed;
    std::array<Cape,4> capes;
    explicit Outline(std::uint64_t key):seed(key),capes{Cape(rng::hash(key,0xCC49,0)),Cape(rng::hash(key,0xCC49,1)),
                                                      Cape(rng::hash(key,0xCC49,2)),Cape(rng::hash(key,0xCC49,3))} {}
    double distance(Point p) const {
        return std::max({capes[0].distance(p),capes[1].distance(-p),
                         capes[2].distance({p.y,-p.x}),capes[3].distance({-p.y,p.x})});
    }
};

inline double settled(std::uint64_t seed,Point at,Point along,double halo=0.) {
    return shelfIslands(seed,at,regionalShore(seed,at,along),halo);
}

// Preserve existing dry land, including the coastal towns. Keep a
// navigable channel where new shores would meet established ones.
inline double extend(std::uint64_t seed,Point at,double original) {
    if (original>=-12000.) return original;
    const auto p=at/edge;
    const double limit=std::max(std::abs(p.x),std::abs(p.y));
    if (limit>=.997) return original;
    static thread_local Outline outline(seed);
    if (outline.seed!=seed) outline=Outline(seed);
    const auto salt=rng::hash(seed,0x1C4E);
    double d=outline.distance(p);
    if (d<-.254) return original;
    d+=.142*noise::fbm(salt,p*3.3,4)+.065*noise::fbm(salt+1,p*9.7,3);
    if (d<-.08) return original;
    if (limit>.78) {
        const double rim=.959-limit+.093*noise::fbm(salt+2,p*4.8,4);
        // Keep open ocean at the corner where four charts meet.
        const double corner=1.219-glm::length(p)+.069*noise::gradient(salt+8,p*7.7);
        d=std::min({d,rim,corner});
    }
    if (std::abs(d)<.08)
        d+=(1.-glm::smoothstep(.032,.08,std::abs(d)))*
            (.033*noise::fbm(salt+3,p*22.,4)+.0088*noise::fbm(salt+4,p*85.,3));
    d*=edge;
    if (std::abs(d)<41000.)
        d+=(1.-glm::smoothstep(6400.,41000.,std::abs(d)))*
           (11200.*noise::fbm(salt+5,at/29800.,4)+2400.*noise::fbm(salt+6,at/6330.,3));
    if (limit>.976) d=std::min(d,(.988+.006*noise::gradient(salt+9,p*17.)-limit)*edge);
    if (d> -original-57400.) {
        const auto channel=39000.+18400.*noise::fbm(salt+7,p*8.3,3);
        d=std::min(d,-original-std::max(24000.,channel));
    }
    return std::max(original,d);
}

struct Shore {
    double distance;
    bool established;
};

inline Shore sample(std::uint64_t seed,Point at,Point along) {
    // Include a submerged margin around the former shelf so its shore
    // distance changes continuously under the new outer land.
    const auto original=settled(seed,at,along,120000.);
    return {extend(seed,at,original),original>0.};
}

}
