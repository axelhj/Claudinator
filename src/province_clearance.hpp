#pragma once

#include "plan.hpp"
#include "province_survey.hpp"

namespace town::province {

// joinDistrict has already inserted a vertex wherever a streamed street
// reaches the permanent survey. Stop on that real intersection instead of
// letting the street continue through an office court or a civic square.
inline void retainFrontages(const Plan& plan,LayoutTile& tile) {
    std::vector<RoadNet::Box> occupied;
    const auto at=layoutCentre(tile.cell);
    const auto& net=plan.roads();
    for (int i=0;i<int(plan.hoods().size());++i) {
        const auto& h=plan.hoods()[i];
        if (h.village || h.districtGroup<128 ||
            glm::any(glm::greaterThan(glm::abs(at-h.centre),glm::dvec2(kLayoutSize*.5+h.reach)))) continue;
        RoadNet::Box bounds;
        for (const auto& road:net.roads) if (road.hood==i && road.continental) {
            for (auto p:road.pts) {
                bounds.lo=glm::min(bounds.lo,p);
                bounds.hi=glm::max(bounds.hi,p);
            }
        }
        // Outer streets vary slightly between successive corners. Allow
        // the last segment to reach the kerb along the whole perimeter.
        bounds.lo+=h.suburb ? 22. : 7.;
        bounds.hi-=h.suburb ? 22. : 7.;
        if (!bounds.empty()) occupied.push_back(bounds);
    }
    if (occupied.empty()) return;
    auto& streets=tile.streets.roads;
    const auto crosses=[&](glm::dvec2 a,glm::dvec2 b) {
        for (const auto& area:occupied) {
            auto p=a,q=b;
            if (cropLine(p,q,area.lo,area.hi)) return true;
        }
        return false;
    };
    std::vector<Road> open;
    open.reserve(streets.size());
    for (auto& r:streets) {
        const auto& line=r.pts;
        std::size_t first=0;
        const auto retain=[&](std::size_t end) {
            if (end<=first+1) return;
            Road part=r;
            part.pts.assign(line.begin()+std::ptrdiff_t(first),line.begin()+std::ptrdiff_t(end));
            part.deadEnd=part.deadEnd && end==line.size();
            open.push_back(std::move(part));
        };
        for (std::size_t k=1;k<line.size();++k) if (crosses(line[k-1],line[k])) {
            retain(k);
            first=k;
        }
        if (first) retain(line.size());
        else open.push_back(std::move(r));
    }
    streets.swap(open);
}

// The city park picker can enclose an entire hamlet in a single 90 m
// brush. Keep at most a fifth of its residential plots for greenspace.
inline void villageGreen(std::vector<Plot>& plots) {
    std::size_t allowance=plots.size()/5;
    for (auto& p:plots) if (p.park && p.site==PublicSite::None && p.zone==grid::Zone::Residential) {
        if (allowance) --allowance;
        else p.park=false;
    }
}

} // namespace town::province
