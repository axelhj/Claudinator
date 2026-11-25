// Building plots (pure, doubles, metres). Each street block of a neighbourhood grid (the
// rectangle between four street nodes, minus the street corridors) is cut into plots by zone:
// residential blocks into two back-to-back rows of narrow plots, the others into four corner
// plots or, sometimes, one plot for the whole block. Every plot faces a street that exists, and
// lies wholly in its neighbourhood, off the greenbelt, clear of the plaza and of the ring road
// and arterials.
#pragma once

#include "neighbourhood.hpp"
#include "roads.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace town {

struct Plot {
    glm::dvec2 centre{0.0};
    glm::dvec2 front{0.0, 1.0};  // unit, from the centre towards its street
    glm::dvec2 size{20.0};       // x along the street, y deep
    int hood = 0;
    grid::Zone zone = grid::Zone::Residential;
    std::uint64_t seed = 0;
    // The plot's right axis (front × up), so (right, front) is a rotation of (+x, +z).
    glm::dvec2 right() const { return {front.y, -front.x}; }
    glm::dvec2 corner(int k) const {  // k = 0..3, counter-clockwise from back-left
        const glm::dvec2 h = size * 0.5;
        const double sx = (k == 1 || k == 2) ? 1.0 : -1.0, sy = k >= 2 ? 1.0 : -1.0;
        return centre + right() * (sx * h.x) + front * (sy * h.y);
    }
};

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads);

}  // namespace town
