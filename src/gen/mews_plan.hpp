#pragma once

#include "gen/mews.hpp"
#include "gen/city_ground.hpp"
#include "plan.hpp"

#include <limits>

namespace gen::mews {

inline bool openBlock(const town::Plot& p) {
    return (p.zone==grid::Zone::Downtown || p.zone==grid::Zone::Office) &&
           !p.park && !p.square && !p.civic && !p.flex && !p.news && !p.cornerShop &&
           p.parking==town::ParkingUse::None && p.site==town::PublicSite::None && !p.outline.angular() && !isPark(p);
}

inline bool eligible(const Placement& p,const town::LayoutTile& tile) {
    return p.plot<-1 && std::size_t(-2-p.plot)<tile.plots.size() && !p.mewsStep && !p.fuel && !p.services && !p.dealership() &&
           !p.cornerShop && !p.outline.angular() && p.facility==Facility::None &&
           p.drive.width==0 && p.walk.width>0 && glm::dot(p.walk.front,p.forward)>.999f &&
           (p.type==BuildingType::Office || p.type==BuildingType::Loft || p.type==BuildingType::HighRise) &&
           openBlock(tile.plots[std::size_t(-2-p.plot)]);
}

inline bool clear(const Path& route,std::span<const Placement> sites) {
    // All solids and reserved entrances, including sheds, stairs and
    // adjacent garage ramps. The box is conservative for an angled house.
    for (const auto& p:sites) {
        if (touches(route,p,p.footprint,kClearance)) return false;
        if (p.patio.present() && touches(route,p,p.patio.bounds,kClearance)) return false;
        for (const auto* walk:{&p.walk,&p.drive}) {
            if (!walk->width) continue;
            const auto end=walk->gate+glm::vec2(0,walk->verge);
            const float size=std::max(walk->width,walk->mouth)+.75f;
            const auto q=[&](glm::vec2 at){
                const auto d=at-p.centre;
                return glm::vec2(glm::dot(d,walk->right()),glm::dot(d,walk->front));
            };
            const auto lo=glm::min(walk->start,end)-glm::vec2(size,.24f);
            const auto hi=glm::max(walk->start,end)+glm::vec2(size,.24f);
            for (int i=0;i<3;++i)
                if (intersects(q(route.line[i])-.5f*(lo+hi),q(route.line[i+1])-.5f*(lo+hi),.5f*(hi-lo)))
                    return false;
        }
    }
    return true;
}

inline bool access(const Path& route,const town::LayoutTile& tile,grid::CellCoord cell) {
    // Avoid fences, park hedges and parked cars, plus buildings whose
    // centre falls in a neighbouring cell. Query the existing plot index,
    // never request another cell's placements while assigning these.
    const auto origin=grid::cellOrigin(cell);
    const auto middle=town::layoutCentre(tile.cell);
    for (auto v:route.line) {
        const auto d=glm::abs(origin+glm::dvec2(v)-middle);
        if (std::max(d.x,d.y)>town::kLayoutSize*.5-55.) return false;
    }
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const auto it=tile.byCell.find(grid::key({cell.x+x,cell.z+z}));
        if (it==tile.byCell.end()) continue;
        for (auto index:it->second) {
            const auto& p=tile.plots[index];
            if (!x && !z && openBlock(p)) continue;
            const auto size=glm::vec2(p.size)*.5f;
            Placement area;
            area.centre=glm::vec2(p.centre-origin);
            area.forward=p.front;
            if (touches(route,area,{-size,size},kClearance)) return false;
        }
    }
    return true;
}

inline bool grade(const Path& route,const town::Plan& plan,glm::dvec2 origin,
                  const town::RoadView& roads) {
    const auto& land=plan.island();
    const auto point=[&](int i){ return origin+glm::dvec2(route.line[i]); };
    for (int i=0;i<3;++i) {
        const auto a=point(i),b=point(i+1);
        const auto length=glm::distance(a,b);
        const int steps=std::max(2,int(std::ceil(length/.85)));
        double previous=land.ground(a);
        for (int j=1;j<=steps;++j) {
            const auto p=glm::mix(a,b,double(j)/steps);
            const double y=land.ground(p);
            if (y<2. || std::abs(y-previous)>.145*length/steps || plan.nearRail(p,3.8)) return false;
            previous=y;
        }
        // The middle of the block must not be a road. The side walks
        // can meet a kerb, but must remain outside the traffic lanes.
        for (const auto& ref:roads.roads) {
            const auto& road=*ref.road;
            const double width=.5*road.width+(i==1 ? kClearance : .45);
            for (std::size_t j=1;j<road.pts.size();++j) {
                const auto v=road.pts[j-1],w=road.pts[j];
                if (town::segmentDistance((a+b)*.5,v,w)>width+.5*length) continue;
                if (town::segmentDistance(a,v,w)<width || town::segmentDistance(b,v,w)<width ||
                    town::segmentDistance(v,a,b)<width || town::segmentDistance(w,a,b)<width) return false;
                const auto turn=[](glm::dvec2 d,glm::dvec2 e){ return d.x*e.y-d.y*e.x; };
                if (turn(w-v,a-v)*turn(w-v,b-v)<0. && turn(b-a,v-a)*turn(b-a,w-a)<0.) return false;
            }
        }
    }
    return true;
}

inline void assign(std::vector<Placement>& sites,const town::Plan& plan,grid::CellCoord cell,
                   const town::LayoutTile& tile,const std::optional<town::RoadView>& roads) {
    for (auto& site:sites) { site.mewsSide=0; site.mewsStep=0; }
    if (!roads || sites.size()<2) return;
    for (std::size_t i=0;i<sites.size();++i) {
        auto& a=sites[i];
        if (!eligible(a,tile)) continue;
        for (std::size_t j=i+1;j<sites.size() && j-i<=std::numeric_limits<std::int16_t>::max();++j) {
            auto& b=sites[j];
            const auto d=b.centre-a.centre;
            if (a.plot==b.plot || glm::dot(a.forward,b.forward)>-.984f ||
                glm::dot(d,d)>60.f*60.f || glm::dot(d,a.forward)>-8.f || !eligible(b,tile)) continue;
            const auto sign=rng::hash(a.seed,b.seed,0x04EB)%2 ? 1 : -1;
            for (int hand:{sign,-sign}) {
                const auto route=path(a,b,hand);
                if (!suitable(route,a,b) || !clear(route,sites) || !access(route,tile,cell) ||
                    !grade(route,plan,grid::cellOrigin(cell),*roads)) continue;
                bool overlap=false;
                each(sites,[&](const Placement&,const Placement&,const Path& other) {
                    for (int k=0;k<3;++k) {
                        const int count=1+int(glm::distance(route.line[k],route.line[k+1]));
                        for (int t=0;t<=count && !overlap;++t)
                            overlap=other.covers(glm::mix(route.line[k],route.line[k+1],float(t)/count),1.54f);
                    }
                });
                if (overlap) continue;
                a.mewsSide=b.mewsSide=std::int8_t(hand);
                a.mewsStep=std::int16_t(j-i);
                b.mewsStep=-a.mewsStep;
                break;
            }
            if (a.mewsStep) break;
        }
    }
}

} // namespace gen::mews
