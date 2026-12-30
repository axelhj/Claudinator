#pragma once

#include "plan.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// The road passes below the deepest part of the box girder. Set the
// clearance from its soffit rather than the top of the railway track.
inline constexpr double kGirderDepth=2.2;
inline constexpr double kStationClearance=kRailFloor+kGirderDepth+5.5;

// The hall faces the platform but sits well outside the tracks. Test the
// actual oriented rectangle, including parallel and short approach roads
// which never intersect the railway centreline.
struct ExpressHall {
    using Point=glm::dvec2;
    static constexpr double offset=kPlatformOut+7., halfWidth=6.5, halfLength=16.;
    Point along,across,centre;
    ExpressHall(const Railway& line,std::size_t i,int side) {
        along=glm::normalize(line.pts[line.next(i)]-line.pts[i]);
        across=Point(-along.y,along.x)*double(side);
        centre=line.pts[i]+across*offset;
    }
    Point local(Point p) const {
        return {glm::dot(p-centre,across),glm::dot(p-centre,along)};
    }
    Point world(Point p) const { return centre+p.x*across+p.y*along; }

    bool span(Point a,Point b,double half,Point& start,Point& finish,
              Point extent={halfWidth,halfLength}) const {
        const auto origin=local(a),delta=local(b)-origin;
        const Point reach=extent+half;
        double lo=0.,hi=1.;
        for (int k=0;k<2;++k) {
            if (std::abs(delta[k])<1.e-9) {
                if (std::abs(origin[k])>reach[k]) return false;
                continue;
            }
            const auto t0=(-reach[k]-origin[k])/delta[k],t1=(reach[k]-origin[k])/delta[k];
            lo=std::max(lo,std::min(t0,t1));
            hi=std::min(hi,std::max(t0,t1));
            if (hi<lo) return false;
        }
        start=glm::mix(a,b,lo);
        finish=glm::mix(a,b,hi);
        return true;
    }

    template<class Visit>
    bool roads(const Road& road,Visit visit) const {
        bool hit=false;
        for (std::size_t k=1;k<road.pts.size();++k) {
            Point a,b;
            if (!span(road.pts[k-1],road.pts[k],road.halfCorridor()+.85,a,b)) continue;
            visit(a,b);
            hit=true;
        }
        return hit;
    }
};

void gradeRailway(Railway&,const terrain::Island&,const RoadNet&,const Plan*);

// Grade the full station footprint before smoothing, including city
// streets drawn only when the surrounding layout tile is streamed in.
// A separate cache avoids retaining plots or roads from this early pass.
inline void clearStationHalls(const Railway& rail,const terrain::Island& land,const RoadNet& net,
                              std::vector<double>& base,std::vector<std::uint8_t>& forced,
                              std::vector<std::uint8_t>& overRoad,const Plan* plan) {
    LayoutCache survey;
    const int n=int(rail.pts.size());
    const int half=int(std::ceil(.5*kPlatform/rail.step));
    for (const auto& stop:rail.stations) {
        const auto i=std::size_t(std::lround(stop.s/rail.step))%rail.pts.size();
        const ExpressHall hall(rail,i,stop.side);
        const auto visit=[&](const RoadNet& network) {
            for (std::size_t r=0;r<network.roads.size();++r) {
                const auto& road=network.roads[r];
                if (!network.near(r,rail.pts[i],.5*kPlatform+40.+road.halfCorridor())) continue;
                const auto clear=[&](glm::dvec2 a,glm::dvec2 b,int first,int last) {
                    const int samples=std::max(1,int(std::ceil(glm::distance(a,b)/kGradeStep)));
                    for (int k=0;k<=samples;++k) {
                        const auto p=glm::mix(a,b,double(k)/samples);
                        base[i]=std::max(base[i],surfaceHeight(land,network,int(r),p)+kStationClearance);
                    }
                    // Keep both the flared bank and the first pier clear.
                    for (int k=first;k<=last;++k) {
                        auto j=std::size_t((int(i)+k+n)%n);
                        forced[j]=overRoad[j]=1;
                    }
                };
                hall.roads(road,[&](auto a,auto b) {
                    const int reach=int(std::ceil(24./rail.step));
                    clear(a,b,-reach,reach);
                });
                // A turn may run under a platform without ever touching
                // the tracks or hall. Follow each actual chord of the line.
                for (int k=-half;k<half;++k) {
                    const auto j=std::size_t((int(i)+k+n)%n);
                    const auto a=rail.pts[j],b=rail.pts[rail.next(j)];
                    ExpressHall strip(rail,j,1);
                    strip.centre=.5*(a+b);
                    const glm::dvec2 extent(kPlatformOut,.5*glm::distance(a,b));
                    for (std::size_t q=1;q<road.pts.size();++q) {
                        glm::dvec2 start,end;
                        if (strip.span(road.pts[q-1],road.pts[q],road.halfCorridor()+.85,start,end,extent))
                            clear(start,end,k-1,k+1);
                    }
                }
            }
        };
        visit(net);
        if (!plan || plan->metro().metros().empty()) continue;
        const double radius=.5*kPlatform+55.;
        const auto lo=layoutAt(rail.pts[i]-radius),hi=layoutAt(rail.pts[i]+radius);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            if (const auto tile=survey.get(*plan,{x,z},false)) visit(tile->streets);
    }
}

} // namespace town
