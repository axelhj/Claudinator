// Building plots (pure, doubles, metres). Plots line the streets and the ring road (where it
// runs through a neighbourhood, behind a verge): walking along each side of every road, plots of seeded width and depth (by zone) are set at the edge of
// the street corridor, facing it, with seeded gaps and empty lots between them. A plot is kept
// only if it lies wholly in its neighbourhood, off the greenbelt and the plaza, clear of every
// road corridor and of the plots placed before it (back-to-back conflicts try a shallower plot,
// then give up). Neighbours with no gap share a side line, which only one of them fences.
// Before them, each residential and office neighbourhood reserves a square: a big plot on its
// collector as near its centre as fits (gen/square.hpp). After them, one or two roomy plots per
// such neighbourhood are marked for flex buildings: the one nearest the square, and half the
// time the one furthest out.
#pragma once

#include "neighbourhood.hpp"
#include "roads.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace town {

inline constexpr double kPlotGap = 0.5;  // m kept clear inside every lot line

enum class ParkingUse : std::uint8_t { None, Surface, Station, Garage };

struct Plot {
    enum : std::uint8_t { kSharedLeft = 1, kSharedRight = 2 };  // side line fenced by the neighbour
    glm::dvec2 centre{0.0};
    glm::dvec2 front{0.0, 1.0};  // unit, from the centre towards its street
    glm::dvec2 size{20.0};       // x along the street, y deep (inside the lot line gap)
    int hood = 0;
    grid::Zone zone = grid::Zone::Residential;
    std::uint64_t seed = 0;
    std::uint8_t shared = 0;
    bool square = false;  // the neighbourhood's square (gen/square.hpp), not a building plot
    bool flex = false;    // takes a flex building (an office front, a workshop behind)
    bool civic = false;   // the civic building facing the neighbourhood's square across a street
    bool park = false;    // one of a downtown park's (gen::isPark has the odd lot too)
    bool tight = false;   // a dense neighbourhood's: its house stands on the pavement
    ParkingUse parking = ParkingUse::None;
    bool news = false;    // the news station's (news.hpp), drawn by gen/news
    // The plot's right axis (front × up), so (right, front) is a rotation of (+x, +z).
    glm::dvec2 right() const { return {front.y, -front.x}; }
    glm::dvec2 corner(int k) const {  // k = 0..3, counter-clockwise from back-left
        const glm::dvec2 h = size * 0.5;
        const double sx = (k == 1 || k == 2) ? 1.0 : -1.0, sy = k >= 2 ? 1.0 : -1.0;
        return centre + right() * (sx * h.x) + front * (sy * h.y);
    }
};

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads, bool metro = false);

}  // namespace town
