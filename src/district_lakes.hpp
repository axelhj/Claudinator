#pragma once

#include "pond_sites.hpp"

#include <algorithm>
#include <vector>

namespace town {

// Reserve occasional broad basins while urban side streets are still lazy.
// Both the commercial spine and the railway have already been surveyed.
// Keep enough dry land at the tile boundaries for all cross-district routes.
inline void reserveDistrictLakes(const Plan& plan,terrain::Island& land,std::span<const Railway> otherExpress={}) {
    if (!land.planetary() || land.jungle()) return;
    const auto& metro=plan.metro();
    const auto& cities=metro.metros();
    using Candidate=std::pair<std::uint64_t,std::uint64_t>;
    std::vector<std::vector<Candidate>> eligible(cities.size());
    for (const auto& [key,tile]:metro.districts()) {
        if (tile.use!=District::InnerResidential && tile.use!=District::Midtown &&
            tile.use!=District::Commercial && tile.use!=District::Suburb) continue;
        const auto& city=cities[tile.metro];
        const auto centre=layoutCentre(tile.cell);
        const auto d=glm::distance(centre,city.centre);
        if (city.radius<5300. || d<1500. || d>std::min(8500.,.61*city.radius) ||
            plan.villageAt(tile.cell)>=0 || metro.builtCoverage(centre)<.7f) continue;
        eligible[tile.metro].emplace_back(rng::hash(plan.seed(),0xCA1DE,key),key);
    }
    pond_sites::Clearances mask(plan,otherExpress);
    mask.protectStreams(land.watershed());
    std::vector<terrain::Pond> lakes;
    for (std::size_t city=0;city<cities.size();++city) {
        auto& candidates=eligible[city];
        const auto p=cities[city].centre;
        const auto key=rng::hash(plan.seed(),0x1A4E,int(p.x),int(p.y));
        if (key%10>=(land.desert() ? 3u : 6u)) continue;
        std::sort(candidates.begin(),candidates.end());
        for (const auto& [seed,id]:candidates) {
            const auto centre=layoutCentre(metro.districts().at(id).cell);
            Rng r(seed);
            const double angle=r.uniform(0.f,6.2831853f);
            const glm::dvec2 axis(std::cos(angle),std::sin(angle));
            auto lake=pond_sites::make(r,axis,r.uniform(186.f,land.desert() ? 238.f : 316.f),false);
            lake.centre=centre+glm::dvec2{r.uniform(-138.f,138.f),r.uniform(-138.f,138.f)};
            lake.blend=r.uniform(30.f,44.f);
            lake.urban=true;
            const auto c=lake.centre;
            const double reach=lake.reach()+22.;
            if (metro.builtCoverage(c)<.7f || !mask.clear(c,reach) ||
                std::any_of(plan.hoods().begin(),plan.hoods().end(),[&](const auto& h) {
                    return glm::distance(c,h.centre)<h.reach*1.35+reach;
                })) continue;
            if (!pond_sites::excavate(plan,lake)) continue;
            lakes.push_back(lake);
            break;
        }
    }
    if (!lakes.empty()) land.setPonds(std::move(lakes));
}

} // namespace town
