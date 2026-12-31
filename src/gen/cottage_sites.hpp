#pragma once

#include "gen/cell.hpp"
#include "gen/forest.hpp"
#include "gen/embankment.hpp"
#include "parking_sites.hpp"

#include <algorithm>
#include <optional>

namespace gen {

inline std::optional<glm::dvec2> lakeFacing(const town::Lake& lake, glm::dvec2 p) {
    if (lake.depth(p) > 0.) return {};
    constexpr double d = .7071067811865475;
    constexpr glm::dvec2 spokes[] = {{1,0},{d,d},{0,1},{-d,d},{-1,0},{-d,-d},{0,-1},{d,-d}};
    double best = .35;
    std::optional<glm::dvec2> front;
    for (const auto dir : spokes) {
        const double depth = lake.depth(p+dir*kBankReach);
        if (depth > best) {
            best = depth;
            front = dir;
        }
    }
    return front;
}

inline bool cottageClear(const town::Plan& plan, glm::dvec2 p, glm::dvec2 front) {
    const auto mid = p+front*20.;
    if (plan.region(p).hood >= 0 || plan.metro().district(p) != town::District::Rural ||
        plan.farmland(p) || plan.waterReserved(p,24.) || plan.onAirfield(mid,38.) || plan.nearRail(mid,38.) ||
        plan.trackDistance(mid,38.) < 38.) return false;
    const auto roads = plan.roadsNear(mid-112.,mid+112.);
    for (const auto& ref : roads.roads)
        if (!town::footprintClearOfRoad(mid,front,{16.,36.},*ref.road)) return false;
    if (Banks(plan,grid::cellAt(p.x,p.y),roads).covers(mid,36.)) return false;
    for (const auto& stop : plan.stops())
        if (glm::distance(mid,stop.centre) < 90.) return false;
    return true;
}

template<class Fit>
void islandCottages(const terrain::Island& land, grid::CellCoord cell, Fit fitPad, std::vector<Placement>& out) {
    const auto origin=grid::cellOrigin(cell);
    for (const auto i:land.ponds().near(origin+grid::kCellSize*.5)) {
        const auto& lake=land.ponds().all()[i];
        if (lake.islet<=0.) continue;
        const auto house=lake.islandCentre();
        if (grid::cellAt(house.x,house.y)!=cell) continue;

        // Cottages share the ocean-island entrance and collision path.
        // On larger knolls a narrow lot also fits a villa without a garage.
        Placement p;
        p.seed=rng::hash(land.seed(),0xCA8A,int(house.x),int(house.y));
        p.type=BuildingType::Villa;
        p.cottage=lake.islet<33. || p.seed%3!=0;
        p.centre=glm::vec2(house-origin);
        p.forward=glm::vec2(-lake.axis);
        p.lot={{-6.5f,-8.f},{6.5f,12.f}};
        p.footprint=villaFootprint(p.model().villa);
        if (!fitPad(land,origin,p,12.f) || p.footing<lake.surface) continue;
        p.walk.front=p.forward;
        p.walk.start={p.entry.start.x,p.entry.start.z+.3f*p.entry.count};
        p.walk.width=.74f;
        p.walk.mouth=.62f;
        p.walk.gate={0.f,p.walk.start.y};
        for (double d=p.walk.start.y+.5;d<1.3*lake.islet;d+=.5) {
            if (lake.bank(house-lake.axis*d)<1.5) break;
            p.walk.gate.y=float(d);
        }
        out.push_back(p);
    }
    land.islets().nearDocks(cell,[&](const terrain::Landing& site) {
        if (grid::cellAt(site.house.x,site.house.y)!=cell) return;
        Placement p;
        p.type=BuildingType::Villa;
        p.cottage=true;
        p.seed=site.seed;
        p.centre=glm::vec2(site.house-origin);
        p.forward=glm::vec2(site.out);
        p.lot={{-7,-7},{7,12}};
        p.footprint=villaFootprint(p.model().villa);
        if (!fitPad(land,origin,p,12.f)) return;
        p.walk.front=p.forward;
        p.walk.start={p.entry.start.x,p.entry.start.z+.3f*p.entry.count};
        p.walk.width=.75f;
        p.walk.mouth=.67f;
        p.walk.gate={0.f,float(glm::distance(site.house,site.pier))+.32f};
        p.lot.max.y=p.walk.gate.y;
        out.push_back(p);
    });
}

template<class Fit>
void riverCottages(const town::Plan& plan,grid::CellCoord cell,const town::PlotView& plots,
                   Fit fitPad,std::vector<Placement>& out) {
    const auto origin=grid::cellOrigin(cell);
    const auto tile=town::layoutAt(origin+grid::kCellSize*.5);
    const auto* site=plan.riverSite(tile);
    if (!site || glm::distance(site->meadow(),origin+grid::kCellSize*.5)>grid::kCellSize*.71+145.) return;
    const auto& land=plan.island();
    const auto front=site->front,bank=site->bank;
    const glm::dvec2 along(front.y,-front.x);
    const auto seed=rng::hash(plan.seed(),0x5249,tile.x,tile.y);
    for (int row=0;row<2;++row) for (int i=-5;i<=5;++i) {
        Rng r(rng::hash(seed,row,i));
        if (r.chance(.19f)) continue;
        const double u=23.*i+11.5*row+r.uniform(-2.f,2.f);
        const auto at=bank+along*u-front*(45.+38.*row+r.uniform(-6.f,6.f));
        if (grid::cellAt(at.x,at.y)!=cell || town::layoutAt(at)!=tile) continue;
        const auto water=land.watershed().sample(at);
        if (!water || water->signedBankDistance<29. || water->signedBankDistance>124. ||
            land.ground(at)<water->surface+.65 || !cottageClear(plan,at,front)) continue;
        if (std::any_of(plots.plots.begin(),plots.plots.end(),[&](const auto& ref) {
            return glm::distance(at,ref.plot->centre)<16.+glm::length(ref.plot->size)*.5;
        })) continue;
        Placement p;
        p.type=BuildingType::Villa;
        p.cottage=p.riverside=true;
        p.seed=r.next();
        p.centre=glm::vec2(at-origin);
        p.forward=glm::vec2(glm::normalize(front+along*double(r.uniform(-.21f,.21f))));
        p.lot={{-7,-7},{7,12}};
        p.footprint=villaFootprint(p.model().villa);
        if (!fitPad(land,origin,p,12.f) || p.base-p.footing>2.8f || p.footing<=water->surface) continue;
        p.walk.front=p.forward;
        p.walk.start={p.entry.start.x,p.entry.start.z+.3f*p.entry.count};
        p.walk.width=.7f;
        p.walk.mouth=.52f;
        p.walk.gate={0,12};
        out.push_back(p);
    }
}

template<class Fit>
std::optional<Placement> lakeCottage(const town::Plan& plan, grid::CellCoord cell,
                                     const town::PlotView& plots, Fit fitPad) {
    const auto& lake = *plan.lake();
    const auto origin = grid::cellOrigin(cell);
    const auto seed = rng::hash(plan.seed(),0xCA81,cell.x,cell.z);
    Rng r(seed);
    constexpr int n = 13;
    constexpr double margin = 30., spacing = (grid::kCellSize-2.*margin)/n;
    for (int j=0; j<n; ++j) for (int i=0; i<n; ++i) {
        const double x = i+r.uniform(), z = j+r.uniform();
        const auto local = margin + glm::dvec2(x,z)*spacing;
        const auto at = origin+local;
        const auto front = lakeFacing(lake,at);
        if (!front) continue;
        const double height = plan.island().ground(at)-lake.surface;
        if (height < 1. || height > 14. || forestDensity(plan,at) < .16f || !cottageClear(plan,at,*front)) continue;
        if (std::any_of(plots.plots.begin(),plots.plots.end(),[&](const auto& ref) {
            return glm::distance(ref.plot->centre,at) < 26. + .5*glm::length(ref.plot->size);
        })) continue;

        Placement p;
        p.type = BuildingType::Villa;
        p.cottage = true;
        p.seed = seed;
        p.centre = glm::vec2(local);
        p.forward = glm::vec2(*front);
        p.lot = {{-7,-7},{7,12}};
        p.footprint = villaFootprint(p.model().villa);
        if (!fitPad(plan.island(),origin,p,12.f) || p.base-p.footing > 2.8f || p.footing < lake.surface) continue;

        auto& w = p.walk;
        w.front = p.forward;
        w.start = {p.entry.start.x,p.entry.start.z+.3f*p.entry.count};
        w.width = .68f;
        w.mouth = .48f;
        w.gate.x = r.uniform(-1.5f,1.5f);
        w.gate.y = w.start.y;
        const glm::dvec2 right(w.right());
        for (float distance = w.start.y+1; distance <= kBankReach; distance += .5f) {
            const auto q = at+*front*(distance+.85);
            if (lake.depth(q) > 0. || lake.depth(q+right*(w.gate.x+.5)) > 0. ||
                lake.depth(q+right*(w.gate.x-.5)) > 0.) break;
            w.gate.y = distance;
        }
        if (w.gate.y < w.start.y+3.f) continue;
        p.lot.max.y = w.gate.y;
        return p;
    }
    return {};
}

}
