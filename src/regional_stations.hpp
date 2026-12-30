#pragma once

#include "plan.hpp"

namespace town::regional::running {

using Point=glm::dvec2;

inline Point normal(Point t) { return {-t.y,t.x}; }

// The route crosses thousands of kilometres. Keep a disposable survey
// index of fixed sites and use exact distances to the candidate chords.
// Sparse layout plots follow the completed railway during streaming.
class Reservations {
    struct Disc { Point p; double radius; };
    static glm::ivec2 bin(Point p) { return glm::ivec2(glm::floor(p/4096.)); }
    std::unordered_map<std::uint64_t,std::vector<Disc>> bins;
    void protect(Point p,double radius) {
        const auto lo=bin(p-radius-2400.),hi=bin(p+radius+2400.);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            bins[grid::pack(x,z)].push_back({p,radius});
    }
public:
    explicit Reservations(const Plan& plan) {
        for (const auto& h:plan.hoods()) protect(h.centre,h.reach+48.);
        for (const auto& item:plan.metro().districts())
            protect(layoutCentre(item.second.cell),kLayoutSize*.708+40.);
        for (const auto& s:plan.stops()) protect(s.centre,84.);
        for (const auto& f:plan.airfields()) {
            const double strip=f.length*.5+kPadEnd;
            const double apron=std::max(-f.padFront(),f.apronTo()+kPadBack);
            protect(f.centre,std::max(std::hypot(strip,apron),f.widebodyAirport()?hub::halfLength+150.:0.)+100.);
        }
        for (const auto& h:plan.harbours()) protect(h.shore,h.halfWidth+h.yardDepth+120.);
        for (const auto& post:plan.outposts()) protect(post.centre,92.);
        for (const auto& lake:plan.island().ponds().all()) protect(lake.centre,lake.reach()+22.);
    }
    bool clear(Point a,Point b,double margin) const {
        const auto k=bin((a+b)*.5);
        const auto it=bins.find(grid::pack(k.x,k.y));
        if (it==bins.end()) return true;
        for (const auto& disc:it->second)
            if (segmentDistance(disc.p,a,b)<disc.radius+margin) return false;
        return true;
    }
};

struct Anchor {
    Point p,along;
    int town=-1,side=0;
    StationWalk walk{};
};

// A village platform belongs to a street endpoint, not the nearest
// settlement by name. Reserve a straight approach for both sets of
// points and leave the access road crossing beyond the stopping cars.
inline std::vector<Anchor> platforms(const Plan& plan,const LocalRail& net,const Reservations& sites) {
    std::vector<Anchor> choices;
    const auto& towns=plan.towns();
    const auto& roads=plan.roads();
    const auto& land=plan.island();
    std::vector<bool> used(towns.size());
    for (std::size_t k=0;k<roads.roads.size();++k) {
        const auto& road=roads.roads[k];
        if (road.town<0 || road.town>=int(towns.size()) || used[road.town] || road.pts.size()<2 ||
            road.highwayRoute() || road.hood>=0 || !plan.roadHasAccess(k)) continue;
        const auto& town=towns[road.town];
        const auto entry=town.villageEntry;
        if (!town.continental || !town.village || glm::length(entry)<1. ||
            glm::distance(entry,town.centre)<100. || glm::distance(land.mainCentre(),entry)>920000. ||
            std::min(glm::distance(road.pts.front(),entry),glm::distance(road.pts.back(),entry))>.4) continue;
        used[road.town]=true;
        const auto out=glm::normalize(entry-town.centre);
        const auto corner=entry+out*136.;
        // Survey the terrain only. Resolving a long lazy road grade for
        // every candidate would eagerly build thousands of unused spurs.
        const double h=land.ground(entry);
        for (int sign:{-1,1}) {
            const auto t=normal(out)*double(sign);
            const auto p=corner-t*132.;
            if (!sites.clear(p-t*1120.,p+t*1120.,36.) || !sites.clear(entry,p,-28.) ||
                plan.waterReserved(p,48.) || net.near(p,60.) || plan.railway().distance(p,60.)<60.) continue;
            bool clear=true;
            for (int j=-3;j<=3;++j) {
                const auto q=p+t*(j*115.);
                if (land.shore(q)<65. || std::abs(land.ground(q)-h)>6.+3.*std::abs(j)) { clear=false; break; }
            }
            if (!clear) continue;
            for (double f:{.25,.5,.75}) {
                const auto q=glm::mix(entry,p,f);
                if (plan.waterReserved(q,10.) || std::abs(land.ground(q)-h)>4.) { clear=false; break; }
            }
            if (clear) choices.push_back({p,t,road.town,sign,{{},entry,int(k),h}});
        }
    }
    return choices;
}

}
