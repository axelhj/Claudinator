#pragma once

#include "noise.hpp"
#include "rng.hpp"

namespace terrain::outer {

// The coastline is sampled in plate coordinates. Use the same stretch,
// slant and curved strait to put offshore landmarks back on the chart.
struct RegionalPlate {
    glm::dvec2 scale,offset;
    double slant;

    RegionalPlate(std::uint64_t salt,bool west) {
        Rng r(salt+unsigned(west)+2);
        scale.x=west ? r.uniform(2.65f,3.35f) : r.uniform(2.20f,2.52f);
        scale.y=west ? r.uniform(2.75f,4.55f) : r.uniform(2.85f,4.00f);
        offset.x=west ? -367000. : 337000.;
        offset.y=r.uniform(-355000.f,355000.f);
        slant=r.uniform(-.18f,.18f);
    }

    static double bend(std::uint64_t salt,double x,double y) {
        return x+572000.*noise::fbm(salt,glm::dvec2(y/1850000.,.39),4);
    }

    glm::dvec2 local(glm::dvec2 q) const {
        auto p=q/scale;
        p.x+=offset.x;
        p.y+=offset.y+p.x*slant;
        return p;
    }

    static glm::dvec2 chart(std::uint64_t seed,glm::dvec2 p,glm::dvec2 along) {
        const auto salt=rng::hash(seed,0xF035);
        const RegionalPlate plate(salt,p.x<0.);
        p.y-=plate.offset.y+p.x*plate.slant;
        p.x-=plate.offset.x;
        auto q=p*plate.scale;
        q.x-=bend(salt,0.,q.y);
        return along*q.x+glm::dvec2(-along.y,along.x)*q.y;
    }
};

}
