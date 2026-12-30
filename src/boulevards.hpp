#pragma once

#include "urban_frontage.hpp"

namespace town {

// The arteries connecting metropolitan neighbourhoods have no single
// neighbourhood ID. Give each side to the nearest urban block, including
// the thin internal strip between two closely spaced blocks. Stop at
// genuine green belts, plots around rail and separate settlements.
inline int boulevardOwner(const std::vector<Neighbourhood>& hoods,glm::dvec2 p) {
    double best=1.e30;
    int owner=-1,nearby=0;
    for (std::size_t i=1;i<hoods.size();++i) {
        const auto& h=hoods[i];
        if (h.zone!=grid::Zone::Downtown || !hasUrbanFrontage(h)) continue;
        const double d=glm::length(p-h.centre);
        if (d>h.reach+85.) continue;
        ++nearby;
        if (d<best) { owner=int(i); best=d; }
    }
    if (owner<0 || (nearby<2 && best>hoods[owner].reach-kGreenbelt)) return -1;
    return owner;
}

template<class Builder>
void infillBoulevards(Builder& b) {
    if (!b.island.planetary() || b.island.desert() || b.hoods.size()<2) return;
    for (const auto& road:b.net.roads) {
        if (road.hood>=0 || road.sidewalk<1. || road.dirt || road.slip || road.layer ||
            road.highwayRoute() || road.crosstown ||
            (road.kind!=RoadKind::Arterial && road.kind!=RoadKind::Collector)) continue;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto start=road.pts[k-1],delta=road.pts[k]-start;
            const double length=glm::length(delta);
            if (length<12.) continue;
            const auto along=delta/length;
            const auto key=rng::hash(b.island.seed(),0xB071,int(start.x*4.),int(start.y*4.),
                                     int(road.pts[k].x*4.),int(road.pts[k].y*4.));
            // Preserve a mix of open corners, paired rows and single sides.
            if (key%12==0) continue;
            for (double side:{-1.,1.}) {
                if (key%4==0 && bool(key&32u)==(side>0.)) continue;
                const auto front=side*glm::dvec2(along.y,-along.x);
                Rng r(rng::hash(key,side>0.));
                bool end=true;
                for (double x=.85;x+10.<=length-.85;) {
                    const double width=std::min(length-.85-x,double(r.uniform(11.5f,17.f)));
                    const auto mid=start+along*(x+.5*width);
                    const int owner=boulevardOwner(b.hoods,mid-front*(road.halfCorridor()+8.));
                    if (owner<0) { x+=7.; end=true; continue; }
                    const auto& hood=b.hoods[owner];
                    Plot p;
                    p.hood=owner;
                    p.front=front;
                    p.zone=grid::Zone::Downtown;
                    p.verge=3.10f; // Two metres for the arterial verge, then steps.
                    p.seed=rng::hash(key,0xF190,int(mid.x*4.),int(mid.y*4.),side>0.);
                    p.rowFloors=std::uint8_t(streetStoreys(hood,key,p.seed,end || x+width+11.>length));
                    bool fit=false;
                    for (double depth:{double(r.uniform(15.f,21.f)),11.}) {
                        p.size={width,depth};
                        p.centre=mid-front*(road.halfCorridor()+p.verge+.5*depth);
                        if (!b.fits(p,true) || slopeAt(b.island,p.centre)>.12) continue;
                        b.add(p);
                        x+=width+(hood.mediterranean ? .68 : 0.);
                        fit=true;
                        break;
                    }
                    if (!fit) x+=4.;
                    end=!fit;
                }
            }
        }
    }
}

}
