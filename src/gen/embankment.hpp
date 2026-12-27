#pragma once
#include "plan.hpp"
#include <algorithm>
#include <cmath>

namespace gen {
inline double bankRun(double drop) { return 1.6+1.6*std::max(0.,drop); }

// A retaining face replaces the fill where a live track runs alongside it.
inline double railLimit(const town::Railway& rail,glm::dvec2 p,glm::dvec2 toe,double y,double run) {
    const double scale=glm::length(toe);
    if(scale<1e-8 || rail.empty()) return run;
    for(double t=0.;t<run*scale;t+=5.) {
        const auto q=p+toe*(t/scale);
        const double s=rail.arcNear(q,14.);
        if(s<0. || rail.bridgeAt(s) || y<rail.heightAt(s)-.6) continue;
        const double d=glm::distance(q,rail.at(s));
        if(d<town::kRailHalf+6.) return std::clamp((t+d-town::kRailHalf-1.)/scale,0.,run);
    }
    return run;
}

class Banks {
    struct Band { glm::dvec2 a,b; double radius; };
    std::vector<Band> bands_;
public:
    Banks(const town::Plan& plan,grid::CellCoord cell,const town::RoadView& view) {
        const auto mid=grid::cellOrigin(cell)+grid::kCellSize*.5;
        const double reach=grid::kCellSize*.71+96.;
        for(const auto& ref:view.roads) {
            const auto& road=*ref.road;
            if(!road.grade || road.sidewalk>0.) continue;
            double arc=0.;
            for(std::size_t i=1;i<road.pts.size();++i) {
                const auto a=road.pts[i-1],b=road.pts[i];
                const double len=glm::distance(a,b),start=arc;
                arc+=len;
                if(len<.01 || town::segmentDistance(mid,a,b)>reach) continue;
                const auto d=(b-a)/len;
                const auto off=glm::dvec2(-d.y,d.x)*(.5*road.width);
                const double centre=glm::dot(mid-a,d);
                const double first=std::max(0.,8.*std::floor((centre-reach)/8.));
                const auto run=[&](double s) {
                    const auto p=a+d*s;
                    const double low=std::min(plan.island().ground(p-off),plan.island().ground(p+off));
                    return bankRun(road.gradeAt(start+s)+.08-low);
                };
                if(first>=len) continue;
                double last=run(first);
                for(double s=first;s<len && s<centre+reach;s+=8.) {
                    const double end=std::min(s+8.,len),next=run(end),width=std::max(last,next);
                    last=next;
                    if(width<2.1) continue;
                    if(std::any_of(plan.roads().viaducts.begin(),plan.roads().viaducts.end(),[&](const auto& deck){
                        return deck.road==ref.seedId && deck.over(start+(s+end)*.5);
                    })) continue;
                    bands_.push_back({a+d*s,a+d*end,.5*road.width+width});
                }
            }
        }
    }
    bool covers(glm::dvec2 p,double margin) const {
        for(const auto& band:bands_)
            if(town::segmentDistance(p,band.a,band.b)<band.radius+margin) return true;
        return false;
    }
};
}
