#pragma once

#include "grid.hpp"
#include "roads.hpp"

#include <algorithm>
#include <vector>

namespace gen {

// Long country roads may cross more than a thousand terrain cells.
// Find the subset that can intersect a planting clearance circle
// once per cell. Every candidate still uses exact segment distances.
class PlantRoads {
    using Point=glm::dvec2;
    struct Span {
        const town::Road* road;
        std::size_t first,last;
    };
    static constexpr double guard=80.;
    const Point lo_,hi_;
    std::vector<Span> spans_;

    Span clip(const town::Road& road) {
        for (auto span:spans_) if (span.road==&road) return span;
        const auto& line=road.pts;
        Span span{&road,line.size(),1};
        for (std::size_t i=1;i<line.size();++i) {
            const auto a=line[i-1],b=line[i];
            if (glm::any(glm::greaterThan(glm::min(a,b),hi_)) ||
                glm::any(glm::lessThan(glm::max(a,b),lo_))) continue;
            span.first=std::min(span.first,i);
            span.last=i+1;
        }
        spans_.push_back(span);
        return span;
    }

public:
    explicit PlantRoads(Point origin) : lo_(origin-guard),hi_(origin+grid::kCellSize+guard) {}

    bool blocked(const town::Road& road,Point p,double margin) {
        const auto& line=road.pts;
        const double r=road.halfCorridor()+margin;
        // Gardens can overhang the owner cell. Retain the full search
        // whenever even one edge of the requested disk is unbounded.
        const auto span=line.size()>20 && glm::all(glm::greaterThanEqual(p-r,lo_)) &&
                        glm::all(glm::lessThanEqual(p+r,hi_)) ? clip(road) : Span{&road,1,line.size()};
        for (auto i=span.first;i<span.last;++i)
            if (town::segmentDistance(p,line[i-1],line[i])<r) return true;
        return false;
    }
};

}
