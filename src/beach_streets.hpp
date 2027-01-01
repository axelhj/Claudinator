#pragma once

#include "seafront.hpp"
#include "parking_sites.hpp"

namespace town::beach {
using P=glm::dvec2;

struct Survey {
    const Plan& plan;
    terrain::Island& land;
    RoadNet& net;
    std::vector<Plot>& plots;
    int town;

    // Join an existing surface street at one of its surveyed nodes.
    // Avoid extending a road through a headland, inlet or harbour yard.
    std::optional<P> link(P end,P inland,double limit,double height) const {
        std::optional<P> result;
        for (const auto& road:net.roads) {
            if (road.slip || road.highwayRoute() || road.dirt || road.layer>0) continue;
            for (const auto p:road.pts) {
                const double length=glm::distance(p,end);
                if (length>limit || length<31. || glm::dot(p-end,inland)<.43*length) continue;
                const int n=int(std::ceil(length/23.));
                bool valid=true;
                double last=height;
                for (int j=1;j<=n && valid;++j) {
                    const auto q=glm::mix(end,p,double(j)/n);
                    const auto h=land.ground(q);
                    valid=h>.25 && land.shore(q)>36. && !land.reservesWater(q,8.) &&
                        !plan.onHarbour(q,10.) && !plan.onAirfield(q,22.) &&
                        std::abs(h-last)<.155*length/n+(j==1 ? 2.5 : 0.);
                    last=h;
                }
                if (valid) result=p,limit=length;
            }
        }
        return result;
    }

    bool space(P p,P inward,P half) const {
        for (const auto& r:net.roads)
            if (!footprintClearOfRoad(p,inward,half,r)) return false;
        const P along(-inward.y,inward.x);
        for (const auto& lot:plots) {
            const auto v=lot.centre-p;
            const auto reach=glm::length(lot.size)*.5;
            if (std::abs(glm::dot(v,inward))<half.y+reach && std::abs(glm::dot(v,along))<half.x+reach)
                return false;
        }
        return true;
    }

    void street(P a,P b,bool dead=false) {
        auto& r=net.roads.emplace_back(RoadKind::Collector,7.,2.,-1,dead,std::vector<P>{a,b},0,town);
        r.continental=true;
    }

    // Turn inland on a tangent before aiming for the nearest junction.
    // Even when the nearest two streets converge towards the market, a
    // driver never has to double straight back around the end of the wall.
    void approach(P end,P along,P inland,P join) {
        const double radius=std::min(16.,glm::dot(join-end,inland)*.39);
        const auto corner=end+along*radius;
        const auto exit=corner+inland*radius;
        street(end,join);
        auto& pts=net.roads.back().pts;
        pts.pop_back();
        for (int i=1;i<=4;++i) {
            const double a=i*(1.57079632679/4.);
            pts.push_back(end+radius*(std::sin(a)*along+(1.-std::cos(a))*inland));
        }
        const double run=std::min(glm::distance(exit,join)*.36,30.);
        const auto control=exit+inland*run;
        const auto out=glm::mix(control,join,.42);
        if (run>10.) for (int i=1;i<=4;++i) {
            const double t=i*.25;
            pts.push_back(glm::mix(glm::mix(exit,control,t),glm::mix(control,out,t),t));
        }
        pts.push_back(join);
        net.roads.back().seafront=true;
    }

    bool stop(Waterfront& walk) {
        const auto& mid=walk.ring[walk.ring.size()/2];
        const P in=mid.outward,axis(-in.y,in.x);
        const auto road=mid.edge(kBeachRoadOffset),lot=mid.edge(kBeachStopOffset);
        if (land.shore(lot)<65. || glm::distance(lot,farmAt(plan.seed(),lot).site)<90.) return false;
        for (const auto& hood:plan.hoods()) if (glm::distance(lot,hood.centre)<hood.reach+60.) return false;
        if (plan.onHarbour(lot,80.) || plan.onAirfield(lot,90.) || land.reservesWater(lot,52.) ||
            !space(road+in*21.,in,{63.,35.})) return false;
        const auto height=std::max(1.7,land.ground(road));
        if (height>4.5) return false;
        for (const double sign:{-1.,1.}) {
            const P end=road+axis*(sign*60.);
            // Keep the entire length of the access road outside the
            // parking rectangle, including a skew approach from town.
            const auto turn=end+in*84.;
            const auto join=link(turn,in,3200.,land.ground(turn));
            if (!join) continue;
            land.level({road+in*26.,axis,{62.,33.},height,10.});
            street(*join,turn);
            street(turn,end);
            street(end,road-axis*(sign*60.),true);
            net.roads.back().seafront=true;
            return true;
        }
        return false;
    }

    void frontage(P road,P in,P axis,int half,int hood) {
        Rng r(rng::hash(plan.seed(),0xC05A,int(road.x),int(road.y)));
        double x=-half+15.;
        while (x+15.<half-10.) {
            const double width=r.uniform(14.f,22.f),depth=r.uniform(13.f,18.f);
            if (x+width>half-10.) break;
            auto& lot=plots.emplace_back();
            lot.hood=hood;
            lot.centre=road+axis*(x+.5*width)+in*(8.+.5*depth);
            lot.front=-in;
            lot.size={width,depth};
            lot.zone=grid::Zone::Residential;
            lot.seed=rng::hash(plan.seed(),0xF09A,int(lot.centre.x),int(lot.centre.y));
            lot.rowFloors=std::uint8_t(r.range(2,5));
            lot.verge=2.5f;
            x+=width+r.uniform(1.1f,4.2f);
        }
    }

    std::optional<Waterfront> centre(const Town& t) {
        // Work from the market towards the nearest beaches, trying a
        // shorter section if there is no long, straight stretch of sand.
        std::vector<std::pair<double,int>> rays;
        const auto ray=[](int i) {return P(std::cos(i*.09817477),std::sin(i*.09817477));};
        for (int i=0;i<64;++i) {
            const P out=ray(i);
            double a=0.,b=1050.;
            if (land.shore(t.centre+out*b)>0.) continue;
            for (int j=0;j<14;++j) {
                const double d=.5*(a+b);
                (land.shore(t.centre+out*d)>0. ? a:b)=d;
            }
            rays.emplace_back(a,i);
        }
        std::sort(rays.begin(),rays.end());
        for (const int half:{135,99,81}) for (const auto& [d,i]:rays) {
            const auto shore=t.centre+ray(i)*d;
            const auto gradient=[&](P v){return land.shore(shore+v)-land.shore(shore-v);};
            const P n{gradient({15.,0.}),gradient({0.,15.})};
            if (glm::length(n)<1.) continue;
            const P in=glm::normalize(n),axis(-in.y,in.x);
            const P mid=shore+in*59.,road=mid+in*13.;
            if (plan.onHarbour(mid,half+40.) || plan.onAirfield(mid,half+55.)) continue;
            bool dry=true;
            for (int x=-half;x<=half && dry;x+=9) {
                const auto p=mid+axis*double(x);
                const auto h=land.ground(p);
                dry=h>.03 && h<3.6 && land.shore(p)>24. && land.ground(p-in*20.)<2.1 &&
                    land.ground(p+in*44.)<9.5 && !land.reservesWater(p+in*16.,27.);
            }
            if (!dry || !space(mid+in*16.,in,{half+21.,27.})) continue;
            const auto a=road-axis*double(half),b=road+axis*double(half);
            constexpr double top=5.45;
            const auto left=link(a,in,730.,top),right=link(b,in,730.,top);
            if (!left && !right) continue;
            land.level({mid+in*24.,axis,{half+20.,19.},top,12.});
            if (left) approach(a,-axis,in,*left);
            if (!left) street(b,a,true);
            else street(a,b,!right);
            net.roads.back().seafront=true;
            if (right) approach(b,axis,in,*right);
            frontage(road,in,axis,half,t.firstHood);
            Waterfront walk{~0u,float(top+.18),7.5,{},{},{}};
            for (int x=-half;x<=half;x+=9) walk.ring.push_back({mid+axis*double(x),in});
            return walk;
        }
        return {};
    }
};
}
