#pragma once

#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace backcountry {

// Use the same runway, apron and water survey as the civilian planner.
bool survey(const terrain::Island& land, Airfield& a);

struct Site {
    glm::dvec2 junction, along;
    std::size_t road;
    std::uint64_t order;
};

// Leave room for the shoulders and grading. Only the two edges meeting
// the proposed junction may enter the access corridor.
inline bool clear(const RoadNet& net, const std::vector<RoadNet::Box>& boxes,
                  const Site& site, const Airfield& a) {
    const auto gate=a.gate(), p=site.junction;
    for (std::size_t r=0;r<boxes.size();++r) {
        const auto& box=boxes[r];
        if (glm::any(glm::greaterThan(box.lo,a.centre+1700.)) ||
            glm::any(glm::lessThan(box.hi,a.centre-1700.))) continue;
        const auto& path=net.roads[r].pts;
        for (std::size_t i=1;i<path.size();++i) {
            const auto v=path[i-1], w=path[i];
            const auto u=a.local(v), t=a.local(w);
            if (std::max(u.x,t.x)>-1400. && std::min(u.x,t.x)<1400. &&
                std::max(u.y,t.y)>-190. && std::min(u.y,t.y)<320.) return false;
            if (r==site.road && (v==p || w==p)) continue;
            if (segmentCross(v,w,p,gate) || segmentDistance(p,v,w)<70. ||
                segmentDistance(v,p,gate)<70. || segmentDistance(w,p,gate)<70.) return false;
        }
    }
    return true;
}

inline bool rural(const Plan& plan, glm::dvec2 p) {
    if (plan.nearRail(p,1700.) || plan.onHarbour(p,2400.)) return false;
    for (const auto& hood:plan.hoods())
        if (glm::distance(p,hood.centre)<hood.reach+3000.) return false;
    for (const auto& field:plan.airfields())
        if (glm::distance(p,field.centre)<(field.military ? 65000. : 8500.)) return false;
    const auto lo=layoutAt(p-1600.), hi=layoutAt(p+1600.);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const glm::ivec2 cell{x,z};
        const auto centre=layoutCentre(cell);
        if (!plan.bounds().contains(grid::cellAt(centre.x,centre.y)) ||
            plan.metro().district(centre)!=District::Rural || !plan.metro().roadsIn(cell).empty()) return false;
    }
    return true;
}

inline bool approach(const terrain::Island& land, const Airfield& a, const Site& site, Road& road) {
    const auto p=site.junction;
    const double bend=site.order%4<2 ? 35. : -35.;
    double previous=land.ground(p);
    for (int i=0;i<=24;++i) {
        const double t=i/24., arc=4.*t*(1.-t);
        const auto q=glm::mix(p,a.gate(),t)+a.along*(bend*arc*arc);
        const double h=land.ground(q);
        if (land.shore(q)<100. || land.reservesWater(q,25.) || land.massif().reserves(q,30.) ||
            (i && std::abs(h-previous)>.10*glm::distance(q,road.pts.back()))) return false;
        if (i==21 && std::abs(h-a.height)>6.) return false;
        previous=h;
        road.pts.push_back(q);
    }
    return true;
}
} // namespace backcountry

// Append after settlement routing. Starting from existing road vertices
// gives the bases a way out without moving any roads, cities or airstrips.
inline void addBackcountryBases(const Plan& plan, terrain::Island& land, RoadNet& net,
                                std::vector<Airfield>& fields) {
    std::vector<backcountry::Site> sites;
    std::vector<RoadNet::Box> boxes(net.roads.size());
    const auto seed=rng::hash(land.seed(),0xB45E);
    for (std::size_t r=0;r<net.roads.size();++r) {
        const auto& road=net.roads[r];
        const auto& path=road.pts;
        for (const auto p:path) {
            boxes[r].lo=glm::min(boxes[r].lo,p);
            boxes[r].hi=glm::max(boxes[r].hi,p);
        }
        if (!road.continental || road.hood>=0 || road.sidewalk>0. || road.slip || road.dirt ||
            (road.kind!=RoadKind::Arterial && road.kind!=RoadKind::Highway)) continue;
        for (std::size_t i=1;i+1<path.size();++i) {
            const auto p=path[i];
            if (glm::length(p)<85000. || glm::distance(p,path[i-1])<75. || glm::distance(p,path[i+1])<75.) continue;
            if (!sites.empty() && glm::distance(sites.back().junction,p)<1200.) continue;
            if (glm::dot(glm::normalize(p-path[i-1]),glm::normalize(path[i+1]-p))<.97) continue;
            sites.push_back({p,glm::normalize(path[i+1]-path[i-1]),r,rng::hash(seed,r,i)});
        }
    }
    std::stable_sort(sites.begin(),sites.end(),[](auto& a,auto& b){return a.order<b.order;});
    // Reserve half the sites for the long routes beyond the mainland cities.
    int nearby=0, distant=0;
    for (const auto& site:sites) {
        auto& count=glm::length(site.junction)>500000. ? distant : nearby;
        if (count>=12) continue;
        for (const double sign:{1.,-1.}) {
            Airfield a;
            a.military=true;
            a.town=-1;
            a.width=kBaseWidth;
            a.length=kBaseLength;
            a.along=site.along;
            a.side=glm::dvec2(-a.along.y,a.along.x)*(site.order%2 ? sign : -sign);
            a.centre=site.junction-a.side*(960.+double(site.order%300))-a.along*kGateU;
            if (!backcountry::rural(plan,a.centre) || !backcountry::survey(land,a)) continue;
            Road road{RoadKind::Arterial,kCountryWidth,0.,-1,false,{},0,-1};
            if (!backcountry::approach(land,a,site,road) || !backcountry::clear(net,boxes,site,a)) continue;
            road.continental=true;
            net.roads.push_back(std::move(road));
            land.level(a.pad());
            fields.push_back(a);
            ++count;
            break;
        }
        if (nearby==12 && distant==12) break;
    }
}

} // namespace town
