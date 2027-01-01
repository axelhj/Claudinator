#pragma once

#include "gen/city_meadow.hpp"
#include "parking_sites.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen::greenway {

inline bool onLot(const town::Plot& lot,Point p,double margin) {
    const auto d=p-lot.centre;
    const auto span=town::parkingHalf(lot)+margin;
    const double x=std::abs(glm::dot(d,lot.right())),z=glm::dot(d,lot.front);
    return (x<=span.x && std::abs(z)<=span.y) ||
           (x<=3.85+margin && z>=0. && z<=lot.size.y*.5+2.05+margin);
}

// Keep the entire lot and its approach in a single cell. The normal lot
// mesh, cars, ramp and collision can then share one owner and orientation.
inline void placeParking(Park& park,auto& sites,const town::Plan& plan,grid::CellCoord cell) {
    const auto mid=park.origin+grid::kCellSize*.5;
    const auto& land=plan.island();
    for (const auto& w:park.paths) {
        if (w.sidewalk || rng::hash(w.id,0xF366)%9!=0) continue;
        const Point entry=(w.from+w.to)*.5;
        if (glm::any(glm::greaterThan(glm::abs(entry-mid),Point(grid::kCellSize*.5-34.)))) continue;
        const auto axis=glm::normalize(w.to-w.from);
        town::Plot lot;
        lot.size={26.,21.};
        lot.seed=rng::hash(w.id,0xF367);
        lot.parking=town::ParkingUse::Surface;
        for (double side:{1.,-1.}) {
            lot.front=Point(-axis.y,axis.x)*(lot.seed&1 ? side : -side);
            lot.centre=entry-lot.front*(lot.size.y*.5+3.);
            const auto [low,high]=town::parkingHeights(land,lot);
            if (high-low>.85 || std::abs(high-land.ground(entry))>.46) continue;
            bool clear=true;
            for (int x=-14;x<=14 && clear;x+=2) for (int z=-12;z<=10;z+=2) {
                const auto p=lot.centre+axis*double(x)+lot.front*double(z);
                if (!sites.open(p) || park.paved(p,.4)) { clear=false; break; }
            }
            if (!clear) continue;
            const auto& walks=plan.waterfronts();
            for (auto id:walks.in(cell)) if (const auto* walk=walks.find(plan,id))
                if (!walk->clearOfGates(lot.centre,22.)) clear=false;
            if (!clear) continue;
            park.parking=lot;
            return;
        }
    }
}

} // namespace gen::greenway
