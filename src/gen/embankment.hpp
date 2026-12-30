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

    // Reserve the sloping parts only. Vegetation beneath an open span is
    // separate from the bank, even on a very long cable-stayed bridge.
    void roadRamps(const town::Plan& plan,const town::Viaduct& v,glm::dvec2 mid,double reach) {
        const auto& road=plan.roads().roads[v.road];
        const bool piers=v.river && !v.pylons.empty();
        const double left=piers ? v.s0+.22*v.ramp : v.a0;
        const double right=piers ? v.s1-.22*v.ramp : v.a1;
        double arc=0.;
        for (std::size_t i=1;i<road.pts.size() && arc<v.s1;++i) {
            const auto a=road.pts[i-1],b=road.pts[i];
            const double len=glm::distance(a,b),start=arc;
            arc+=len;
            if (arc<=v.s0 || len<.01 || (start>=left && arc<=right) ||
                town::segmentDistance(mid,a,b)>reach) continue;
            const auto d=(b-a)/len,n=glm::dvec2(-d.y,d.x)*(.5*road.width);
            const auto width=[&](double s) {
                const auto p=a+d*s;
                const double deck=road.grade ? road.gradeAt(start+s) :
                    v.top(start+s,town::roadHeight(plan.island(),p));
                const double low=std::min(plan.island().ground(p-n),plan.island().ground(p+n));
                return .5*road.width+std::min(18.5,bankRun(deck+.1-low));
            };
            const double centre=glm::dot(mid-a,d);
            const double first=std::max({0.,v.s0-start,8.*std::floor((centre-reach)/8.)});
            const double last=std::min({len,v.s1-start,centre+reach});
            for (double s=first;s<last;s+=8.) {
                const double end=std::min(s+8.,last);
                if (start+s>=left && start+end<=right) continue;
                bands_.push_back({a+d*s,a+d*end,std::max(width(s),width(end))});
            }
        }
    }

    void railRamps(const town::Plan& plan,grid::CellCoord cell) {
        const auto& net=plan.localRail();
        for (const int id:net.in(cell)) {
            const auto& r=net.lines[id].route;
            for (const auto i:r.segmentsIn(cell)) {
                if (r.bridge[i]) continue;
                const auto j=r.next(i);
                const double drop=std::max(r.height[i]-r.ground[i],r.height[j]-r.ground[j]);
                // The normal vegetation setback already covers 9 metres.
                if (drop<2.) continue;
                const auto radius=[&](std::size_t k) {
                    const auto p=r.pts[k],n=r.normalAt(k)*2.3;
                    const double low=std::min(plan.island().ground(p-n),plan.island().ground(p+n));
                    return 2.3+std::min(13.,bankRun(r.height[k]-low));
                };
                const auto width=std::max(radius(i),radius(j));
                if (width>8.3) bands_.push_back({r.pts[i],r.pts[j],width});
            }
        }
    }
public:
    Banks(const town::Plan& plan,grid::CellCoord cell,const town::RoadView& view) {
        const auto mid=grid::cellOrigin(cell)+grid::kCellSize*.5;
        const double reach=grid::kCellSize*.71+96.;
        railRamps(plan,cell);
        for (const auto& deck:plan.roads().viaducts)
            if (plan.roads().near(deck.road,mid,reach)) roadRamps(plan,deck,mid,reach);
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
