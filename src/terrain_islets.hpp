#pragma once

#include "grid.hpp"

#include <glm/glm.hpp>

#include <unordered_map>

#include <cmath>
#include <vector>

namespace terrain {

// The foam, ground mesh, map, boat depth and collision queries must all
// sample the same shoreline. Positive distances are on the dry side.
struct Islet {
    glm::dvec2 centre, axis, half;
    double height, phase;
    int chain = 0; // zero denotes the central harbour and its original skerries

    double radius() const { return glm::length(half)+18.; }

    // Exposed chains share a prevailing wave direction. The sheltered
    // side retains beaches suitable for cottages and small boat landings.
    bool cliffs() const { return chain % 4 == 2; }
    glm::dvec2 windward() const { return {-axis.y, axis.x}; }
    double exposure(glm::dvec2 p) const {
        if (!cliffs()) return 0.;
        const auto d = p - centre;
        return glm::smoothstep(.08, .58, glm::dot(d, windward()) / half.y +
                               .13 * std::sin(glm::dot(d, axis) * .057 + phase));
    }

    double shore(glm::dvec2 p) const {
        const auto d = p-centre;
        const glm::dvec2 q(glm::dot(d,axis), d.y*axis.x-d.x*axis.y);
        if (chain) {
            // A rounded, tapering spine with coves on alternating sides. Keep
            // the ends smooth and a dry core even for the smallest skerries.
            const double t = q.x/half.x;
            const double v = q.y/half.y - .22*std::sin(3.9*t+phase);
            const double scallop = .14*std::sin(6.*t-phase)+.09*std::sin(10.*v+phase);
            const double coast = (1.-std::sqrt(t*t+v*v)+scallop)*half.y;
            return std::min(coast, radius()-glm::length(q));
        }
        const double radius = std::min(half.x,half.y)*.64;
        const auto wall = glm::abs(q)-half+radius;
        const double coast = radius-glm::length(glm::max(wall,0.))-std::min(0.,std::max(wall.x,wall.y));
        if (coast < -95.) return coast;
        // Irregular coves separated by short, rocky points.
        const double lobe = std::sin(.041*q.x+.023*q.y+phase)+std::cos(.019*q.x-.062*q.y-phase);
        const double detail=6.*lobe+2.7*std::sin(.113*q.x+.087*q.y+phase);
        return coast+detail*glm::smoothstep(-95.,-72.,coast);
    }
};

// The cottage faces the pier. Along the same axis the path ends on
// shore, the boards cross the bank and the boat points into the channel.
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
    void add(Islet island) {
        const double r = island.radius()+100.;
        lo = glm::min(lo,island.centre-r);
        hi = glm::max(hi,island.centre+r);
        const auto first=grid::cellAt(island.centre.x-r,island.centre.y-r);
        const auto last=grid::cellAt(island.centre.x+r,island.centre.y+r);
        for (int z=first.z; z<=last.z; ++z) for (int x=first.x; x<=last.x; ++x)
            byCell[grid::pack(x,z)].push_back(std::uint32_t(islands.size()));
        islands.push_back(island);
    }
    bool near(glm::dvec2 p) const {
        return p.x>=lo.x && p.x<=hi.x && p.y>=lo.y && p.y<=hi.y;
    }
    const List& nearby(glm::dvec2 p) const {
        static const List none;
        const auto it=byCell.find(grid::key(grid::cellAt(p.x,p.y)));
        return it==byCell.end() ? none : it->second;
    }
    double shore(glm::dvec2 p) const {
        double d = -1e9;
        for (const auto i : nearby(p)) d = std::max(d,islands[i].shore(p));
        return d;
    }
    template<class Sample>
    void shape(glm::dvec2 p, Sample& base) const {
        for (const auto i : nearby(p)) {
            const auto& island=islands[i];
            const double coast = island.shore(p);
            if (coast <= -84.) continue;
            double h = coast >= 0. ? island.height*glm::smoothstep(0.,21.,coast) : coast*.31;
            if (island.chain && coast>=0.) {
                const auto q=p-island.centre;
                const double knolls=.83+.11*std::sin(q.x*.05+island.phase)+.06*std::sin(q.y*.077);
                h=std::min(island.height,3.8)*glm::smoothstep(0.,18.,coast)
                    +std::max(0.,island.height-3.8)*knolls*glm::smoothstep(18.,island.half.y,coast);
            }
            const double wall = island.exposure(p);
            if (wall > 0.) {
                // Leave the zero contour fixed, with a steep drop below the
                // waterline and resistant strata rising just above the surf.
                const double along = glm::dot(p-island.centre, island.axis);
                const double rim = 6.2 + 1.65 * std::sin(along*.11 + island.phase);
                const double ridge = .85 + .15 * std::sin(along*.058 - island.phase);
                const double lift = std::min(36., island.half.y * .48) * ridge;
                h += wall * (lift * glm::smoothstep(0., rim, coast)
                           - 7. * glm::smoothstep(0., 8., -coast));
            }
            base.shore = std::max(base.shore,coast);
            base.height = glm::mix(base.height,std::max(base.height,h),glm::smoothstep(-84.,-40.,coast));
            if (coast >= 0.) base.weight = {1.-wall,0.,wall};
        }
    }
};

}
