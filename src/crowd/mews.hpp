#pragma once

#include "crowd/service_walks.hpp"
#include "gen/mews_plan.hpp"

namespace crowd::mews {

inline constexpr double kHalfWidth=.68;

struct Gate {
    int lane=-1;
    double s=0.;
};

inline Gate gate(const traffic::Lanes& walks,glm::dvec2 at,glm::dvec2 front,glm::dvec2 direction) {
    const auto c=grid::cellAt(at.x,at.y);
    for (int z:{0,-1,1}) for (int x:{0,-1,1}) {
        const auto it=walks.byCell.find(grid::key({c.x+x,c.z+z}));
        if (it==walks.byCell.end()) continue;
        for (int id:it->second) {
            const auto& l=walks.lanes[id];
            if (l.link || !l.roadSide) continue;
            const auto s=service::station(l,at+front*l.halfWidth);
            if (s<1.38 || s>l.length()-1.38 || glm::dot(l.dir(s),direction)<.93) continue;
            return {id,s};
        }
    }
    return {};
}

// A rounded inside corner is still at least a metre from the wall.
// Both ends remain at their original kerbs even on a tapering street.
inline traffic::Lane path(const gen::mews::Path& route,glm::dvec2 origin,bool reverse) {
    traffic::Lane lane;
    lane.pts.reserve(12);
    const auto& line=route.line;
    lane.pts.push_back(origin+glm::dvec2(line[0]));
    for (int i=1;i<=2;++i) {
        const auto p=line[i],a=p+1.36f*glm::normalize(line[i-1]-p),b=p+1.36f*glm::normalize(line[i+1]-p);
        for (int k=0;k<=4;++k) {
            const float t=k*.25f;
            const auto q=glm::mix(glm::mix(a,p,t),glm::mix(p,b,t),t);
            lane.pts.push_back(origin+glm::dvec2(q));
        }
    }
    lane.pts.push_back(origin+glm::dvec2(line.back()));
    if (reverse) std::reverse(lane.pts.begin(),lane.pts.end());
    lane.speed=kWalkSpeed;
    lane.halfWidth=kHalfWidth;
    traffic::measure(lane);
    return lane;
}

// A house may sit anywhere inside its lot, including one off-centre
// wing of a courtyard. Project both *whole* lots onto the lane axis,
// then measure the narrowest possible gap over one shared wall run.
// A setback can only increase the gap between the rear boundary lines.
inline bool facing(const town::Plot& a,const town::Plot& b) {
    if (glm::dot(a.front,b.front)>-.98399) return false;
    const auto d=a.centre-b.centre;
    const auto across=glm::normalize(a.front-b.front);
    const auto along=glm::dvec2(across.y,-across.x);
    const double gap=glm::dot(d,across);
    if (gap<6.) return false;
    const double c=glm::dot(a.front,across),s=glm::dot(a.front,along);
    const double offset=glm::dot(d,along);
    const auto half=[&](glm::dvec2 size){ return .5*(size.x*c+size.y*std::abs(s)); };
    const double left=std::max(offset-half(a.size),-half(b.size));
    const double right=std::min(offset+half(a.size),half(b.size));
    constexpr double run=gen::mews::kMinRun-.05;
    if (right-left<run) return false;
    const double start=gap-.5*(a.size.y+b.size.y)/c;
    const double x=s>0. ? right-run : left+run;
    return start+(offset-2.*x)*s/c<gen::mews::kMaxGap+.15;
}

// On a fresh tile request actual placements only for viable cells
// within the active sidewalk graph.
inline bool potential(const town::LayoutTile& tile,std::span<const std::uint32_t> indices) {
    for (std::size_t i=0;i<indices.size();++i) {
        const auto& a=tile.plots[indices[i]];
        if (!gen::mews::openBlock(a)) continue;
        for (std::size_t j=i+1;j<indices.size();++j) {
            const auto& b=tile.plots[indices[j]];
            if (facing(a,b) && gen::mews::openBlock(b)) return true;
        }
    }
    return false;
}

template<class Join>
void passages(const town::Plan& plan,const town::LayoutTile& tile,const traffic::Lanes& walks,Join join) {
    if (plan.frame().jungle()) return;
    constexpr int n=town::kCellsPerLayoutSide;
    for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
        const grid::CellCoord cell{tile.cell.x*n+x,tile.cell.y*n+z};
        const auto key=grid::key(cell);
        if (!walks.byCell.contains(key)) continue;
        const auto it=tile.byCell.find(key);
        if (it==tile.byCell.end() || !potential(tile,it->second)) continue;
        const auto sites=gen::planCell(plan,cell);
        const auto o=grid::cellOrigin(cell);
        gen::mews::each(sites,[&](const auto& a,const auto& b,const gen::mews::Path& route) {
            for (const bool reverse:{false,true}) {
                const auto direction=glm::dvec2(route.along)*(reverse ? -1. : 1.);
                const auto left=gate(walks,o+glm::dvec2(route.line.front()),a.forward,direction);
                const auto right=gate(walks,o+glm::dvec2(route.line.back()),b.forward,direction);
                if (left.lane<0 || right.lane<0 || left.lane==right.lane) continue;
                join(reverse ? right : left,reverse ? left : right,path(route,o,reverse));
            }
        });
    }
}

} // namespace crowd::mews
