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
    enum class Kind { Mainland, Island };
    Point root,axis,side;
    double inverse,bend,base,neck,tip;
    double branch=0.,start=-2.;

    explicit Cape(std::uint64_t salt,Kind kind=Kind::Mainland) {
        Rng r(salt);
        if (kind==Kind::Island) {
            // Farther out, turn along the shelf. When the waist
            // pinches shut the ridge emerges as an island chain.
            const double across=r.uniform(-.82f,.75f);
            const double turn=across>r.uniform(-.4f,.35f) ? -1. : 1.;
            const double toward=std::clamp(across+turn*r.uniform(.29f,.86f),-.895,.895);
            root={r.uniform(.59f,.88f),across};
            axis=Point(r.uniform(.876f,.980f),toward)-root;
            inverse=1./glm::dot(axis,axis);
            side=Point(-axis.y,axis.x)*std::sqrt(inverse);
            bend=r.uniform(-.2565f,.243f);
            base=r.uniform(.0122f,.0666f);
            tip=r.uniform(.0313f,.122f);
            neck=r.uniform(-.121f,.022f);
            // Bound the entire chain including the coastal noise.
            start=root.x+std::min(0.,axis.x)+std::min(0.,side.x*bend)-
                  std::max(base,tip)-std::max(0.,neck)-.141;
            return;
        }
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
        if (base<0. || p.x<start) return -1.;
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
    std::uint64_t seed,salt;
    std::array<Cape,4> capes,islands;
    explicit Outline(std::uint64_t key)
        :seed(key),salt(rng::hash(key,0xC478)),
         capes{Cape(rng::hash(key,0xCC49,0)),Cape(rng::hash(key,0xCC49,1)),
               Cape(rng::hash(key,0xCC49,2)),Cape(rng::hash(key,0xCC49,3))},
         islands{Cape(salt,Cape::Kind::Island),Cape(salt+1,Cape::Kind::Island),
                 Cape(salt+2,Cape::Kind::Island),Cape(salt+3,Cape::Kind::Island)} {}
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
inline double extend(const Outline& outline,Point at,Point p,double limit,double original) {
    const auto salt=rng::hash(outline.seed,0x1C4E);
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

// Smaller offshore arcs break up long open crossings without changing
// dry mainland or cape samples. Even the outermost points retain a
// strip of navigable ocean on both sides of a chart boundary.
inline double offshore(const Outline& outline,Point at,Point p,double limit,double coast) {
    const auto& arc=outline.islands;
    const auto salt=outline.salt;
    double d=std::max(p.x>0. ? arc[0].distance(p) : arc[1].distance(-p),
                      p.y>0. ? arc[2].distance({p.y,-p.x}) : arc[3].distance({-p.y,p.x}));
    if (d<-.141) return coast;
    d+=.1*noise::fbm(salt+4,p*6.4,4)+.04*noise::fbm(salt+5,p*15.3,3);
    if (d<-.048) return coast;
    if (limit>.78) d=std::min(d,.976-limit+.098*noise::fbm(salt+6,p*7.1,4));
    if (std::abs(d)<.048)
        d+=(1.-glm::smoothstep(.018,.048,std::abs(d)))*
            (.026*noise::fbm(salt+7,p*31.,4)+.009*noise::fbm(salt+9,p*89.,3));
    d*=edge;
    if (std::abs(d)<41000.)
        d+=(1.-glm::smoothstep(6400.,41000.,std::abs(d)))*
            (11200.*noise::fbm(salt+10,at/29800.,4)+2400.*noise::fbm(salt+11,at/6330.,3));
    if (limit>.971) d=std::min(d,(.989+.006*noise::gradient(salt+12,p*17.)-limit)*edge);
    return std::max(coast,std::min(d,-coast-31000.));
}

struct Shore {
    double distance;
    // In a province containing several coasts, settle the established
    // land first, then the capes, then the new offshore arcs.
    enum Priority { Offshore, Mainland, Established } priority;
};

inline Shore sample(std::uint64_t seed,Point at,Point along) {
    // Include a submerged margin around the former shelf so its shore
    // distance changes continuously under the new outer land.
    const auto original=settled(seed,at,along,120000.);
    if (original>=-12000.) return {original,original>0. ? Shore::Established : Shore::Offshore};
    const auto p=at/edge;
    const double limit=std::max(std::abs(p.x),std::abs(p.y));
    if (limit>=.997) return {original,Shore::Offshore};
    static thread_local Outline outline(seed);
    if (outline.seed!=seed) outline=Outline(seed);
    const auto mainland=extend(outline,at,p,limit,original);
    if (mainland>=-12000.) return {mainland,mainland>0. ? Shore::Mainland : Shore::Offshore};
    return {offshore(outline,at,p,limit,mainland),Shore::Offshore};
}

}
