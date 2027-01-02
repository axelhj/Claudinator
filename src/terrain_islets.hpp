#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <unordered_map>

#include <cmath>
#include <vector>

namespace terrain {

struct Sample;

// The foam, ground mesh, map, boat depth and collision queries must all
// sample the same shoreline. Positive distances are on the dry side.
struct Islet {
    glm::dvec2 centre, axis, half;
    double height, phase;
    int chain = 0; // zero denotes the central harbour and its original skerries

    double radius() const { return glm::length(half)+18.; }

    bool cliffs() const { return chain % 4 == 2; }
    glm::dvec2 windward() const { return {-axis.y, axis.x}; }
    double exposure(glm::dvec2 p) const;

    double shore(glm::dvec2 p) const;
};

struct Landing {
    glm::dvec2 house, out, pier;
    std::uint64_t seed;
    double deck, length;
    bool concrete() const { return (seed >> 6) % 5 == 0; }
    bool boathouse() const { return (seed >> 11) % 4 == 0; }
    glm::dvec2 berth() const {
        return pier+out*(length-2.6)+glm::dvec2(out.y,-out.x)*2.65;
    }
};

class IsletGroup {
    glm::dvec2 lo{1e18}, hi{-1e18};
    std::vector<Islet> islands;
    std::vector<Landing> landings;
    using List=std::vector<std::uint32_t>;
    std::unordered_map<std::uint64_t,List> byCell;
public:
    const auto& all() const { return islands; }
    const auto& docks() const { return landings; }
    template<class Visit> void nearDocks(grid::CellCoord cell, Visit visit) const {
        const auto middle=grid::cellOrigin(cell)+grid::kCellSize*.5;
        if (middle.x<lo.x-grid::kCellSize || middle.x>hi.x+grid::kCellSize ||
            middle.y<lo.y-grid::kCellSize || middle.y>hi.y+grid::kCellSize) return;
        for (const auto& dock : landings)
            if (glm::all(glm::lessThan(glm::abs(dock.pier-middle),glm::dvec2(grid::kCellSize*.5+55.)))) visit(dock);
    }
    void addLanding(Landing site) { landings.push_back(site); }
    void add(Islet island);
    bool near(glm::dvec2 p) const {
        return p.x>=lo.x && p.x<=hi.x && p.y>=lo.y && p.y<=hi.y;
    }
    const List& nearby(glm::dvec2 p) const {
        static const List none;
        const auto it=byCell.find(grid::key(grid::cellAt(p.x,p.y)));
        return it==byCell.end() ? none : it->second;
    }
    double shore(glm::dvec2 p) const;
    void shape(glm::dvec2 p, Sample& base) const;
};

}
