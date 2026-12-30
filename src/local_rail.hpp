#pragma once

#include "railway.hpp"

namespace town {

// The quiet end of a village platform opens onto the actual road
// surface. The access path is also a reservation for streamed vegetation.
struct StationWalk {
    glm::dvec2 from{}, to{};
    int road=-1;
    double height=0.;
};

struct LocalStation {
    RailPlatform platform;
    int line, town;
    bool interchange;
    int express;
    double s;
    StationWalk walk{};
};

struct LevelCrossing {
    glm::dvec2 centre, along;
    double halfWidth, height;
};

struct LocalLine {
    Railway route;
    std::vector<std::uint8_t> crossing;
    std::vector<LevelCrossing> signs;
    std::size_t firstStation{};
    // Signed displacement from the stopping track to the through
    // alignment, zero outside a turnout. Short circuits have no points.
    std::vector<float> mainOffset{};
    std::unordered_multimap<std::uint64_t,std::size_t> walks{};
    bool regional() const { return !mainOffset.empty(); }
    double offset(double s) const {
        if (mainOffset.empty()) return 0.;
        const auto k=route.wrap(s)/route.step;
        const auto i=std::min(std::size_t(k),mainOffset.size()-1);
        return glm::mix(double(mainOffset[i]),double(mainOffset[route.next(i)]),k-i);
    }
    glm::dvec2 lo{1.e10}, hi{-1.e10};
};

struct LocalRail {
    std::vector<LocalStation> stations;
    std::vector<LocalLine> lines;
    std::unordered_map<std::uint64_t,std::vector<int>> index;
    const std::vector<int>& in(grid::CellCoord cell) const {
        static const std::vector<int> none;
        const auto it=index.find(grid::key(cell));
        return it==index.end() ? none : it->second;
    }
    bool near(glm::dvec2 p,double radius) const {
        for (const int line:in(grid::cellAt(p.x,p.y))) {
            const auto& l=lines[line];
            const auto& r=l.route;
            if (r.distance(p,radius)<radius) return true;
            if (!l.regional()) continue;
            const auto arc=r.arcNear(p,radius+8.);
            if (arc>=0. && glm::distance(p,r.at(arc)+r.normal(arc)*l.offset(arc))<radius) return true;
            const auto [first,end]=l.walks.equal_range(grid::key(grid::cellAt(p.x,p.y)));
            for (auto wi=first;wi!=end;++wi) {
                const auto& w=stations[wi->second].walk;
                if (w.road>=0 && segmentDistance(p,w.from,w.to)<radius+2.) return true;
            }
        }
        return false;
    }
};

}
