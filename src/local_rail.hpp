#pragma once

#include "railway.hpp"

namespace town {

struct LocalStation {
    RailPlatform platform;
    int line, town;
    bool interchange;
    int express;
    double s;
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
        for (const int line:in(grid::cellAt(p.x,p.y)))
            if (lines[line].route.distance(p,radius)<radius) return true;
        return false;
    }
};

}
