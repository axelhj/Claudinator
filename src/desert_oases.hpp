#pragma once

#include "pond_sites.hpp"

namespace town::desert {

// A chain of small spring-fed basins along the main routes, with scattered
// salt-flat springs in the interior. Buildings, rail, runways and tracks
// reserve their entire footprint before the bank is graded.
inline void survey(const Plan& plan,terrain::Island& land) {
    pond_sites::Clearances mask(plan);
    pond_sites::Distribution spacing(plan);
    const auto urbanLakes=land.ponds().all();
    for (const auto& lake:urbanLakes) spacing.plant(lake.centre);
    std::vector<terrain::Pond> ponds;
    const auto extent=plan.bounds().half();
    const auto spring=[&](glm::dvec2 p,Rng& rng) {
        const double a=rng.uniform(0.f,3.141593f);
        const float major=rng.uniform(34.f,74.f);
        auto lake=pond_sites::make(rng,{std::cos(a),std::sin(a)},major,false);
        lake.centre=p;
        lake.blend=47.;
        const double r=lake.reach();
        if (glm::any(glm::greaterThan(glm::abs(p)+r,extent)) || land.shore(p)<r+78. ||
            spacing.tooClose(p,2400.) || !mask.clear(p,r+22.) ||
            !pond_sites::ruralTile(plan,p,r+16.) || !pond_sites::excavate(plan,lake)) return false;
        lake.depth=std::min(lake.depth,4.7f);
        ponds.push_back(lake);
        spacing.plant(p);
        return true;
    };
    for (const auto& road:plan.roads().roads) {
        if (road.slip || !road.continental || road.pts.size()<2) continue;
        const auto start=road.pts.front();
        Rng rng(rng::hash(plan.seed(),0x0716,int(start.x),int(start.y),int(road.kind)));
        double next=rng.uniform(0,12500);
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto d=road.pts[k]-road.pts[k-1];
            const double length=glm::length(d);
            for (;next<length;next+=rng.uniform(7200,13200)) {
                const auto axis=d/length;
                const auto anchor=road.pts[k-1]+axis*next;
                const auto normal=glm::dvec2(-axis.y,axis.x);
                const double gap=rng.uniform(158,337);
                for (double side:{-1.,1.}) if (spring(anchor+normal*(gap*side),rng)) break;
            }
            next-=length;
        }
    }
    // More frequent on the connected mainland, sparse on remote islands.
    for (const double stride:{8800.,62400.}) {
        const bool central=stride<10000.;
        const auto limit=central ? glm::min(extent,glm::dvec2(510000.)) : extent;
        const auto count=glm::ivec2(glm::ceil(limit/stride));
        if (plan.frame().streaming && !central) continue;
        const auto [low,high]=province::range(plan.frame(),stride,count);
        for (int z=low.y;z<high.y;++z) for (int x=low.x;x<high.x;++x) {
            Rng rng(rng::hash(plan.seed(),0x3945,x,z,int(stride)));
            const auto p=(glm::dvec2(x,z)+glm::dvec2{rng.uniform(),rng.uniform()})*stride;
            if (plan.frame().streaming || central==(glm::length(p)<510000.)) spring(p,rng);
        }
    }
    ponds.insert(ponds.end(),urbanLakes.begin(),urbanLakes.end());
    land.setPonds(std::move(ponds));
}
}
