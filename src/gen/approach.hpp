#pragma once

#include "plan.hpp"
#include "scene.hpp"

namespace gen {

// Only elevated ramps need the surrounding roads. Keep one broad-phase
// list per cell and include both sides of any section near a streaming seam.
// A reference to the owner is only compared on primary roads in Plan.
class FillClearance {
    const town::Plan& plan_;
    grid::CellCoord cell_;
    struct Strip {
        glm::dvec2 a,b;
        double radius;
        const town::Road* owner;
    };
    bool surveyed_=false;
    std::vector<Strip> strips_;

    void survey() {
        surveyed_=true;
        const auto centre=grid::cellOrigin(cell_)+grid::kCellSize*.5;
        const auto near=plan_.roadsNear(cell_,80.);
        for (const auto& ref:near.roads) {
            const auto& road=*ref.road;
            const auto width=road.halfCorridor()+2.1;
            const auto owner=ref.seedId<plan_.roads().roads.size() &&
                             &road==&plan_.roads().roads[ref.seedId] ? &road : nullptr;
            for (std::size_t k=1;k<road.pts.size();++k) {
                const auto a=road.pts[k-1],b=road.pts[k];
                if (town::segmentDistance(centre,a,b)>grid::kCellSize*.71+48.+width) continue;
                strips_.push_back({a,b,width,owner});
            }
        }
    }

public:
    FillClearance(const town::Plan& plan,grid::CellCoord cell):plan_(plan),cell_(cell) {}

    // Conservatively reserve the disk enclosing the whole outer slope.
    // This leaves a retaining wall where a widened toe would spill onto
    // a road, another line, a farm drive, or a canal or town centre.
    bool allows(glm::dvec2 edge,glm::dvec2 toe,const town::Road* road,const town::Railway* line) {
        const auto mid=(edge+toe)*.5;
        const double radius=glm::distance(mid,toe);
        const auto zone=plan_.zoneAt(mid);
        if (zone==grid::Zone::Downtown || zone==grid::Zone::Office ||
            plan_.waterReserved(mid,radius*.7) || plan_.trackDistance(mid,radius+4.)<radius+4.) return false;
        if (plan_.railway().distance(mid,town::kRailHalf+radius+2.)<town::kRailHalf+radius+2.) return false;
        const auto& local=plan_.localRail();
        for (const int id:local.in(grid::cellAt(mid.x,mid.y))) {
            const auto& other=local.lines[id].route;
            if (&other!=line && other.distance(mid,radius+5.5)<radius+5.5) return false;
        }
        if (!surveyed_) survey();
        for (const auto& strip:strips_) {
            if (road && strip.owner==road) continue;
            if (town::segmentDistance(mid,strip.a,strip.b)<radius+strip.radius) return false;
        }
        return true;
    }
};

inline void tintEmbankments(const terrain::Island& land,glm::dvec2 origin,
                            std::vector<Vertex>& out,std::size_t first) {
    if (!land.desert()) return;
    for (auto k=first;k<out.size();++k) {
        auto& v=out[k];
        if (v.material==std::uint32_t(Material::Ground))
            v.color=land.desertTint(origin+glm::dvec2(v.pos.x,v.pos.z));
    }
}

}
